module;

#include <SDL3/SDL.h>

module fungl:surface;

import std;
import :context;
import :frame;
import :error;
import :events;
import :graphics;
import :release_window;
import :renderer;
import :render_state;
import :resolved_state;
import :sdl_error;
import :shader_program;
import :window;

namespace fungl::detail
{
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    struct StateEntry
    {
        RenderState local;
        ResolvedState resolved;
    };

    // The rest of most of one display refresh interval, for pacing a frame that reaches no screen.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    [[nodiscard]] auto PresentWait(std::chrono::nanoseconds elapsed, float refreshRate) noexcept -> std::chrono::nanoseconds
    {
        constexpr float fallbackRate = 60;
        // Bounds the wait, and keeps the interval representable for a tiny rate.
        constexpr float slowestRate = 1;
        // The negated comparison also catches NaN.
        const float rate = !(refreshRate > 0) ? fallbackRate : std::max(refreshRate, slowestRate);
        const auto interval = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::duration<double>{1.0 / rate});

        // Aim a little short of the interval. A loop that another window's vsync already paces then
        // gets no extra wait, and a wait left by a slow frame shrinks instead of drifting into a dropped frame.
        constexpr std::chrono::nanoseconds::rep targetParts = 9;
        constexpr std::chrono::nanoseconds::rep intervalParts = 10;
        const auto target = interval * targetParts / intervalParts;
        return target - std::clamp(elapsed, std::chrono::nanoseconds::zero(), target);
    }
}

namespace fungl
{
    struct Window::Surface : std::enable_shared_from_this<Surface>
    {
        std::shared_ptr<Context> context;
        detail::ClaimedWindow window;
        detail::TriangleRenderer renderer;
        const SDL_WindowID id{SDL_GetWindowID(window.get())};
        const SDL_GPUTextureFormat target{SDL_GetGPUSwapchainTextureFormat(context->device.get(), window.get())};
        std::shared_ptr<EventHandler> handler;
        std::vector<Event> events;
        Color clearColor{};
        detail::Frame pending;
        std::optional<Size> logicalSize;
        detail::ResolvedState root;

        std::vector<detail::StateEntry> states;
        std::expected<void, Error> redrawResult;
        // When display() last finished.
        std::chrono::steady_clock::time_point displayed;
        SDL_GPUPresentMode presentMode{SDL_GPU_PRESENTMODE_VSYNC};
        bool watching{};
        bool redrawing{};
        bool closeRequested{};

        Surface(std::shared_ptr<Context> sharedContext, detail::ClaimedWindow claimedWindow, detail::BlendPipelines fillPipelines)
            : context{std::move(sharedContext)}, window{std::move(claimedWindow)}, renderer{std::move(fillPipelines)}
        {
        }

        ~Surface()
        {
            if (watching)
            {
                SDL_RemoveEventWatch(watch, this);
                context->windows.erase(id);

                if (context->focused == id)
                {
                    context->focused = 0;
                }
            }
        }

        Surface(const Surface&) = delete;
        Surface(Surface&&) = delete;
        auto operator=(const Surface&) -> Surface& = delete;
        auto operator=(Surface&&) -> Surface& = delete;

        [[nodiscard]] auto dispatchEvent(const Event& event) -> std::expected<void, Error>;

        auto statePop() noexcept -> void
        {
            if (!closeRequested && !std::empty(states))
            {
                states.pop_back();
            }
        }

        [[nodiscard]] auto size() -> std::expected<Size, Error>
        {
            Size dimensions{};

            if (!SDL_GetWindowSize(window.get(), &dimensions.width, &dimensions.height))
            {
                return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_GetWindowSize");
            }

            // A responsive root can change under a long-lived scope. Rebuild
            // only the active stack. Previously submitted draws own their views.
            const auto extent = logicalSize.value_or(dimensions);

            if (extent != root.extent && extent.width > 0 && extent.height > 0)
            {
                root.extent = extent;
                const detail::ResolvedState* parent = &root;

                for (auto& entry : states)
                {
                    entry.resolved = detail::ResolveState(*parent, entry.local);
                    parent = &entry.resolved;
                }
            }

            return dimensions;
        }

        // Every pipeline was built for one swapchain format. SDL's backends derive it from the
        // composition, which stays SDR, but SDL does not promise that. Undo a switch that changes it.
        [[nodiscard]] auto setPresentMode(SDL_GPUPresentMode next, SDL_GPUTextureFormat expected) -> std::expected<void, Error>
        {
            constexpr auto composition = SDL_GPU_SWAPCHAINCOMPOSITION_SDR;
            auto* const device = context->device.get();

            if (!SDL_SetGPUSwapchainParameters(device, window.get(), composition, next))
            {
                return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_SetGPUSwapchainParameters");
            }

            if (SDL_GetGPUSwapchainTextureFormat(device, window.get()) != expected)
            {
                // Best effort. The caller learns that the switch failed either way.
                std::ignore = SDL_SetGPUSwapchainParameters(device, window.get(), composition, presentMode);
                return std::unexpected{
                    Error{.code = ErrorCode::WindowOperationFailed, .message = "The present mode would change the swapchain format"}};
            }

            presentMode = next;
            return {};
        }

        [[nodiscard]] auto present() -> std::expected<bool, Error>
        {
            auto windowSize = size();

            if (!windowSize)
            {
                return std::unexpected{std::move(windowSize.error())};
            }

            return renderer.present(context->device.get(), window.get(), *windowSize, logicalSize);
        }

        // A modal resize can block SDL_PollEvent until the user lets go of the border.
        static auto SDLCALL watch(void* userdata, SDL_Event* event) noexcept -> bool
        {
            constexpr int synchronousRedraw = 1;

            if (event->type != SDL_EVENT_WINDOW_EXPOSED || event->window.data1 != synchronousRedraw || !SDL_IsMainThread())
            {
                return true;
            }

            auto* const target = static_cast<Surface*>(userdata);

            if (event->window.windowID != target->id || target->redrawing || target->closeRequested || !target->redrawResult)
            {
                return true;
            }

            const auto surface = target->weak_from_this().lock();

            if (!surface)
            {
                return true;
            }

            surface->redrawing = true;

            try
            {
                if (auto dimensions = surface->size(); !dimensions)
                {
                    surface->redrawResult = std::unexpected{std::move(dimensions.error())};
                }
                else
                {
                    surface->redrawResult = surface->dispatchEvent(EventWindow{EventWindow::Type::RedrawRequested});
                }

                // Present once, reusing the last submitted frame if the handler didn't draw.
                if (surface->redrawResult && !surface->closeRequested)
                {
                    // Never pace here. Waiting inside SDL's event watch would stall the resize.
                    if (auto presented = surface->present(); !presented)
                    {
                        surface->redrawResult = std::unexpected{std::move(presented.error())};
                    }
                }
            }
            catch (...)
            {
                // Even a failure allocating a diagnostic must not unwind through SDL.
                surface->redrawResult = std::unexpected{Error{.code = ErrorCode::PresentationFailed, .message = {}}};
            }

            surface->redrawing = false;
            return true;
        }
    };

    auto Window::Surface::dispatchEvent(const Event& event) -> std::expected<void, Error>
    {
        // A callback can replace itself. Its captures must survive until it returns.
        const auto current = handler;

        try
        {
            if (current)
            {
                auto handled = (*current)(event);

                if (!handled)
                {
                    return std::unexpected{std::move(handled.error())};
                }

                if (*handled)
                {
                    return {};
                }
            }

            if (detail::IsCloseRequest(event))
            {
                closeRequested = true;
            }

            return {};
        }
        catch (const std::exception& error)
        {
            return std::unexpected{Error{.code = ErrorCode::EventHandlerFailed, .message = error.what()}};
        }
        catch (...)
        {
            return std::unexpected{Error{.code = ErrorCode::EventHandlerFailed, .message = "Event handler threw an unknown exception"}};
        }
    }
}
