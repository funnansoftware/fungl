module;

#include <SDL3/SDL.h>
#ifdef SDL_PLATFORM_MACOS
#include "CocoaTextInput.h"
#endif

module fungl:surface;

import std;
import :context;
import :error;
import :events;
import :graphics;
import :input_state;
import :release_window;
import :renderer;
import :render_surface;
import :resolved_state;
import :sdl_error;
import :shader_program;
import :render_window;
import :video;
import :window_frames;

namespace fungl::detail
{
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

    // NOLINTNEXTLINE(misc-use-internal-linkage)
    struct QueuedEvent
    {
        Event event;
        std::shared_ptr<const InputState> held;
        bool releasedCapture{};
    };

    // NOLINTNEXTLINE(misc-use-internal-linkage)
    struct FocusState
    {
        Uint64 timestamp{};
        std::array<bool, SDL_SCANCODE_COUNT> keys{};
        SDL_MouseButtonFlags buttons{};
    };
}

namespace fungl
{
    struct RenderWindow::Surface : detail::RenderSurface
    {
        static constexpr int SynchronousRedraw = 1;

        detail::ClaimedWindow window;
#ifdef SDL_PLATFORM_MACOS
        detail::CocoaTextInput textInput;
#endif
        std::optional<detail::WindowFrames> screenshots;
        const SDL_WindowID id{SDL_GetWindowID(window.get())};
        std::weak_ptr<Surface> watchTarget;
        std::shared_ptr<EventHandler> handler;
        std::vector<detail::QueuedEvent> events;
        bool restoreHeldInput{};
        std::vector<detail::FocusState> focusStates;
        InputState input;
        std::expected<void, Error> redrawResult;
        // When display() last finished.
        std::chrono::steady_clock::time_point displayed;
        SDL_GPUPresentMode presentMode{SDL_GPU_PRESENTMODE_VSYNC};
        bool dropHasPayload{};
        std::atomic<bool> suspended{false};
        std::atomic<bool> missedLifecycle{false};
        bool watching{};
        bool redrawing{};

        Surface(std::shared_ptr<detail::Context> sharedContext, detail::ClaimedWindow claimedWindow, detail::ShaderTarget format,
                detail::BlendPipelines fill)
            : RenderSurface{std::move(sharedContext), format, std::move(fill)}, window{std::move(claimedWindow)}
        {
        }

        ~Surface()
        {
            if (watching)
            {
                SDL_RemoveEventWatch(watch, this);
                std::ignore = releaseCapture();
                context->windows.erase(id);

                if (context->focused == id)
                {
                    context->focused = 0;
                }

                if (context->unhandledOwner == id)
                {
                    context->unhandledOwner = 0;
                    context->unhandledHandler = nullptr;
                }
            }
        }

        Surface(const Surface&) = delete;
        Surface(Surface&&) = delete;
        auto operator=(const Surface&) -> Surface& = delete;
        auto operator=(Surface&&) -> Surface& = delete;

        [[nodiscard]] auto dispatchEvent(const Event& event) -> std::expected<void, Error>;

        [[nodiscard]] auto releaseCapture() const noexcept -> bool
        {
            if (context->captureOwner != id)
            {
                return true;
            }

            context->captureOwner = 0;
            return SDL_CaptureMouse(false);
        }

        [[nodiscard]] auto endsCapture(const Event& event) const noexcept -> bool
        {
            if (const auto* state = std::get_if<EventWindow>(&event))
            {
                using enum EventWindow::Type;
                return state->type == LostFocus || state->type == Backgrounding || state->type == Backgrounded || state->type == Hidden
                       || state->type == Minimized;
            }

            const auto* mouse = std::get_if<EventMouse>(&event);
            return mouse != nullptr && mouse->type == EventMouse::Type::ButtonReleased && std::empty(input.mouseButtonsHeld());
        }

        auto enqueue(const Event& event) -> void
        {
            // A different window may pump a focus loss long before this window dispatches it.
            // Release now, once. Mouse releases need the button state at dispatch instead.
            auto& queued = events.emplace_back(event);

            if (context->captureOwner == id && std::holds_alternative<EventWindow>(event) && endsCapture(event))
            {
                queued.releasedCapture = true;
                std::ignore = releaseCapture();
            }
        }

        [[nodiscard]] auto size() -> std::expected<Size, Error>
        {
            Size dimensions{};

            if (!SDL_GetWindowSize(window.get(), &dimensions.width, &dimensions.height))
            {
                return detail::SDLError(ErrorCode::WindowOperationFailed, "SDL_GetWindowSize");
            }

            // A responsive root can change under a long-lived scope. The first
            // viewport resets placement and camera and fixes its own extent.
            // Its clip is independent of the root until presentation.
            const auto extent = logicalSize.value_or(dimensions);

            if (extent != root.extent && extent.width > 0 && extent.height > 0)
            {
                root.extent = extent;
                const detail::ResolvedState* parent = &root;

                for (auto& entry : states)
                {
                    if (entry.local.viewport)
                    {
                        break;
                    }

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

            return renderer.present(context->device.get(), window.get(), *windowSize, logicalSize, screenshots);
        }

        // By the time we poll, SDL's keyboard and mouse may already include later presses.
        auto captureFocus(const SDL_WindowEvent& event) noexcept -> void
        {
            if (!restoreHeldInput || event.windowID != id || closeRequested)
            {
                return;
            }

            try
            {
                auto& state = focusStates.emplace_back();
                state.timestamp = event.timestamp;

                if (SDL_GetKeyboardFocus() == window.get())
                {
                    int count{};
                    const auto* keys = SDL_GetKeyboardState(&count);
                    std::ranges::copy_n(keys, std::min(count, static_cast<int>(SDL_SCANCODE_COUNT)), std::begin(state.keys));
                }

                if (SDL_GetMouseFocus() == window.get())
                {
                    state.buttons = SDL_GetMouseState(nullptr, nullptr);
                }
            }
            catch (...)
            {
                // Report the failure at the next dispatch. Exceptions cannot pass through SDL.
                redrawResult = std::unexpected{Error{.code = ErrorCode::WindowOperationFailed, .message = {}}};
            }
        }

        static auto SDLCALL watch(void* userdata, SDL_Event* event) noexcept -> bool
        {
            if (event->type >= SDL_EVENT_WILL_ENTER_BACKGROUND && event->type <= SDL_EVENT_DID_ENTER_FOREGROUND)
            {
                auto& owner = *static_cast<Surface*>(userdata);
                owner.suspended = event->type != SDL_EVENT_DID_ENTER_FOREGROUND;

                if (!detail::Video::postLifecycle(owner.id, *event))
                {
                    owner.missedLifecycle = true;
                }

                return true;
            }

            if (event->type == SDL_EVENT_WINDOW_FOCUS_GAINED && SDL_IsMainThread())
            {
                static_cast<Surface*>(userdata)->captureFocus(event->window);
                return true;
            }

            // A modal resize can block SDL_PollEvent until the user lets go of the border.
            if (event->type != SDL_EVENT_WINDOW_EXPOSED || event->window.data1 != SynchronousRedraw || !SDL_IsMainThread())
            {
                return true;
            }

            auto* const target = static_cast<Surface*>(userdata);

            if (event->window.windowID != target->id || target->suspended || target->redrawing || target->closeRequested || !target->redrawResult)
            {
                return true;
            }

            // Keep the surface alive if the redraw handler replaces its window.
            const auto surface = target->watchTarget.lock();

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

    auto RenderWindow::Surface::dispatchEvent(const Event& event) -> std::expected<void, Error>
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
