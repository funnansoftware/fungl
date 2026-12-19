module;

#include <SDL3/SDL.h>
#ifdef __EMSCRIPTEN__
#include <emscripten/em_js.h>
#endif

module fungl;
import std;
import :renderer;

namespace fungl
{
    namespace detail
    {
#ifdef __EMSCRIPTEN__
        // Asyncify lets the browser composite the canvas before the next iteration.
        EM_ASYNC_JS(void, funglWaitForFrame, (), { await new Promise(requestAnimationFrame); });
#endif

        struct Video
        {
            const bool initialized{SDL_InitSubSystem(SDL_INIT_VIDEO)};

            Video() = default;

            ~Video()
            {
                if (initialized)
                {
                    SDL_QuitSubSystem(SDL_INIT_VIDEO);
                }
            }

            Video(const Video&) = delete;
            Video(Video&&) = delete;
            auto operator=(const Video&) -> Video& = delete;
            auto operator=(Video&&) -> Video& = delete;
        };

        struct ReleaseWindow
        {
            SDL_GPUDevice* device;

            auto operator()(SDL_Window* window) const noexcept -> void
            {
                SDL_ReleaseWindowFromGPUDevice(device, window);
                SDL_DestroyWindow(window);
            }
        };

        using ClaimedWindow = std::unique_ptr<SDL_Window, ReleaseWindow>;

        [[nodiscard]] auto createWindow(SDL_GPUDevice* device) -> std::expected<ClaimedWindow, Error>
        {
            constexpr Size initialSize{1280, 720};
            constexpr auto flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
            std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window{SDL_CreateWindow("fungl", initialSize.width, initialSize.height, flags),
                                                                             SDL_DestroyWindow};
            if (!window)
            {
                return sdlError(ErrorCode::WindowCreationFailed, "SDL_CreateWindow");
            }
            if (!SDL_ClaimWindowForGPUDevice(device, window.get()))
            {
                return sdlError(ErrorCode::WindowCreationFailed, "SDL_ClaimWindowForGPUDevice");
            }
            return ClaimedWindow{window.release(), ReleaseWindow{device}};
        }

        constexpr auto windowEvent(Uint32 type) noexcept -> EventWindow::Type
        {
            using enum EventWindow::Type;
            switch (type)
            {
                case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                    return Closed;
                case SDL_EVENT_WINDOW_RESIZED:
                    return Resized;
                case SDL_EVENT_WINDOW_FOCUS_GAINED:
                    return Focused;
                case SDL_EVENT_WINDOW_FOCUS_LOST:
                    return LostFocus;
                default:
                    return Unknown;
            }
        }
    }

    struct Window::Context
    {
        detail::Video video;
        std::unique_ptr<SDL_GPUDevice, decltype(&SDL_DestroyGPUDevice)> device{nullptr, SDL_DestroyGPUDevice};
        std::unordered_map<SDL_WindowID, Surface*> windows;

        auto pollEvents() -> void;

        // All windows on the main thread share one device and SDL event queue.
        [[nodiscard]] static auto acquire() -> std::expected<std::shared_ptr<Context>, Error>
        {
            static std::weak_ptr<Context> current;
            if (auto context = current.lock())
            {
                return context;
            }
            auto context = std::make_shared<Context>();
            if (!context->video.initialized)
            {
                return detail::sdlError(ErrorCode::InitializationFailed, "SDL_InitSubSystem");
            }
            context->device.reset(SDL_CreateGPUDevice(detail::shaderFormats, false, nullptr));
            if (!context->device)
            {
                return detail::sdlError(ErrorCode::DeviceCreationFailed, "SDL_CreateGPUDevice");
            }
            current = context;
            return context;
        }
    };

    struct Window::Surface : std::enable_shared_from_this<Surface>
    {
        std::shared_ptr<Context> context;
        detail::ClaimedWindow window;
        detail::Pipeline pipeline;
        const SDL_WindowID id{SDL_GetWindowID(window.get())};
        EventHandler handler;
        std::vector<Event> events;
        Color clearColor{};
        std::vector<Triangle> triangles;
        Color frameColor{};
        std::vector<Triangle> frame;
        std::expected<void, Error> redrawResult;
        bool watching{};
        bool redrawing{};
        bool closeRequested{};

        Surface(std::shared_ptr<Context> sharedContext, detail::ClaimedWindow claimedWindow, detail::Pipeline graphicsPipeline)
            : context{std::move(sharedContext)}, window{std::move(claimedWindow)}, pipeline{std::move(graphicsPipeline)}
        {
        }

        ~Surface()
        {
            if (watching)
            {
                SDL_RemoveEventWatch(watch, this);
                context->windows.erase(id);
            }
        }

        Surface(const Surface&) = delete;
        Surface(Surface&&) = delete;
        auto operator=(const Surface&) -> Surface& = delete;
        auto operator=(Surface&&) -> Surface& = delete;

        [[nodiscard]] auto dispatchEvent(EventWindow event) -> std::expected<void, Error>;

        [[nodiscard]] auto getSize() const -> std::expected<Size, Error>
        {
            Size size{};
            if (!SDL_GetWindowSize(window.get(), &size.width, &size.height))
            {
                return detail::sdlError(ErrorCode::WindowOperationFailed, "SDL_GetWindowSize");
            }
            return size;
        }

        [[nodiscard]] auto present() const -> std::expected<void, Error>
        {
            auto size = getSize();
            if (!size)
            {
                return std::unexpected{std::move(size.error())};
            }
            return detail::present(context->device.get(), window.get(), pipeline.get(), *size, frameColor, frame);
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
                surface->redrawResult = surface->dispatchEvent(EventWindow{EventWindow::Type::RedrawRequested});
                // Present once, reusing the last submitted frame if the handler didn't draw.
                if (surface->redrawResult && !surface->closeRequested)
                {
                    surface->redrawResult = surface->present();
                }
            }
            catch (...)
            {
                // Even a failure allocating a diagnostic must not unwind through SDL.
                surface->redrawResult = std::unexpected{Error{ErrorCode::PresentationFailed, {}}};
            }
            surface->redrawing = false;
            return true;
        }
    };

    Window::Window(std::shared_ptr<Surface> surface) noexcept : surface_{std::move(surface)}
    {
    }

    auto Window::create() -> std::expected<Window, Error>
    {
        auto context = Context::acquire();
        if (!context)
        {
            return std::unexpected{std::move(context.error())};
        }
        auto* const device = (*context)->device.get();
        auto window = detail::createWindow(device);
        if (!window)
        {
            return std::unexpected{std::move(window.error())};
        }
        auto pipeline = detail::createPipeline(device, window->get());
        if (!pipeline)
        {
            return std::unexpected{std::move(pipeline.error())};
        }

        auto surface = std::make_shared<Surface>(std::move(*context), std::move(*window), std::move(*pipeline));
        if (!surface->id)
        {
            return detail::sdlError(ErrorCode::WindowCreationFailed, "SDL_GetWindowID");
        }
        if (!SDL_AddEventWatch(Surface::watch, surface.get()))
        {
            return detail::sdlError(ErrorCode::WindowCreationFailed, "SDL_AddEventWatch");
        }
        surface->watching = true;
        surface->context->windows.emplace(surface->id, surface.get());
        return Window{std::move(surface)};
    }

    auto Window::isOpen() const noexcept -> bool
    {
        return surface_ && !surface_->closeRequested;
    }

    auto Window::close() noexcept -> void
    {
        if (!surface_)
        {
            return;
        }
        surface_->closeRequested = true;
        if (!surface_->redrawing)
        {
            surface_.reset();
        }
    }

    auto Window::getSize() const -> std::expected<Size, Error>
    {
        if (!isOpen())
        {
            return Size{};
        }
        return surface_->getSize();
    }

    auto Window::setEventHandler(EventHandler handler) noexcept -> void
    {
        if (isOpen())
        {
            surface_->handler = std::move(handler);
        }
    }

    auto Window::sendEvent(const Event& e) -> void
    {
        if (isOpen())
        {
            surface_->events.push_back(e);
        }
    }

    auto Window::Context::pollEvents() -> void
    {
        SDL_Event event{};
        while (SDL_PollEvent(&event))
        {
            if (event.type == SDL_EVENT_QUIT)
            {
                // SDL may also send a close request for the last window.
                constexpr auto isClose = [](const Event& e) { return std::get<EventWindow>(e).type == EventWindow::Type::Closed; };
                for (auto* window : windows | std::views::values)
                {
                    if (!std::ranges::any_of(window->events, isClose))
                    {
                        window->events.push_back(EventWindow{EventWindow::Type::Closed});
                    }
                }
                continue;
            }

            const auto type = detail::windowEvent(event.type);
            if (type != EventWindow::Type::Unknown)
            {
                if (const auto it = windows.find(event.window.windowID); it != std::end(windows))
                {
                    it->second->events.push_back(EventWindow{type});
                }
            }
        }
    }

    auto Window::Surface::dispatchEvent(EventWindow event) -> std::expected<void, Error>
    {
        if (!handler)
        {
            if (event.type == EventWindow::Type::Closed)
            {
                closeRequested = true;
            }
            return {};
        }

        try
        {
            return handler(event);
        }
        catch (const std::exception& error)
        {
            return std::unexpected{Error{ErrorCode::EventHandlerFailed, error.what()}};
        }
        catch (...)
        {
            return std::unexpected{Error{ErrorCode::EventHandlerFailed, "Event handler threw an unknown exception"}};
        }
    }

    auto Window::processEvents() -> std::expected<void, Error>
    {
        if (!surface_ || surface_->redrawing)
        {
            return {};
        }

        const auto surface = surface_;
        surface->context->pollEvents();
        if (surface != surface_)
        {
            // A synchronous redraw moved the window. Leave its result for the new owner.
            return {};
        }

        // A handler can close the surface and report an error in the same redraw.
        auto redrawResult = std::exchange(surface->redrawResult, {});
        if (surface->closeRequested)
        {
            close();
            return redrawResult;
        }
        if (!redrawResult)
        {
            return redrawResult;
        }

        // Callbacks may close the window or enqueue events for the next poll.
        const auto pending = std::exchange(surface->events, {});
        for (auto it = std::begin(pending); it != std::end(pending); ++it)
        {
            auto result = surface->dispatchEvent(std::get<EventWindow>(*it));
            if (surface->closeRequested)
            {
                if (surface == surface_)
                {
                    close();
                }
                return result;
            }
            if (!result || surface != surface_)
            {
                // Resume with the undelivered events first, even after a move.
                surface->events.insert(std::begin(surface->events), std::next(it), std::end(pending));
                return result;
            }
        }
        return {};
    }

    auto Window::clear(Color color) noexcept -> void
    {
        if (isOpen())
        {
            surface_->clearColor = color;
            surface_->triangles.clear();
        }
    }

    auto Window::draw(const Triangle& triangle) -> void
    {
        if (isOpen())
        {
            surface_->triangles.push_back(triangle);
        }
    }

    auto Window::display() -> std::expected<void, Error>
    {
        if (!isOpen())
        {
            return {};
        }
        // During a synchronous redraw the event watch presents the frame once.
        surface_->frameColor = surface_->clearColor;
        std::swap(surface_->frame, surface_->triangles);
        surface_->triangles.clear();
        if (surface_->redrawing)
        {
            return {};
        }
        auto result = surface_->present();
        if (!result)
        {
            return result;
        }
#ifdef __EMSCRIPTEN__
        detail::funglWaitForFrame();
#endif
        return {};
    }
}
