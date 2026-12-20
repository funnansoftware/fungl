module;

#include <SDL3/SDL.h>
#ifdef __EMSCRIPTEN__
#include <emscripten/em_js.h>
#endif

module fungl;
import std;
import :context;
import :release_window;
import :renderer;
import :sdl_error;
import :surface;

namespace fungl
{
    namespace detail
    {
#ifdef __EMSCRIPTEN__
        // Asyncify lets the browser composite the canvas before the next iteration.
        EM_ASYNC_JS(void, funglWaitForFrame, (), { await new Promise(requestAnimationFrame); });
#endif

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

    auto Window::size() const -> std::expected<Size, Error>
    {
        if (!isOpen())
        {
            return Size{};
        }

        return surface_->size();
    }

    auto Window::setEventHandler(EventHandler handler) -> void
    {
        if (isOpen())
        {
            surface_->handler = handler ? std::make_shared<EventHandler>(std::move(handler)) : nullptr;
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
            surface_->pending.clear();
        }
    }

    auto Window::pendingDrawList() noexcept -> std::shared_ptr<DrawList>
    {
        if (!isOpen())
        {
            return {};
        }

        // Keep the list alive even if a custom drawable closes the window.
        return {surface_, &surface_->pending};
    }

    auto Window::display() -> std::expected<void, Error>
    {
        if (!isOpen())
        {
            return {};
        }

        // During a synchronous redraw the event watch presents the frame once.
        surface_->renderer.setFrame(surface_->clearColor, surface_->pending);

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
