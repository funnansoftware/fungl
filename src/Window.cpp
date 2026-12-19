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
            Video()
            {
                if (!SDL_InitSubSystem(SDL_INIT_VIDEO))
                {
                    throw SdlError{"SDL_InitSubSystem"};
                }
            }

            ~Video()
            {
                SDL_QuitSubSystem(SDL_INIT_VIDEO);
            }

            Video(const Video&) = delete;
            Video(Video&&) = delete;
            auto operator=(const Video&) -> Video& = delete;
            auto operator=(Video&&) -> Video& = delete;
        };

        struct Context
        {
            Video video;
            std::unique_ptr<SDL_GPUDevice, decltype(&SDL_DestroyGPUDevice)> device{SDL_CreateGPUDevice(shaderFormats, false, nullptr),
                                                                                   SDL_DestroyGPUDevice};
            std::unordered_map<SDL_WindowID, Window*> windows;

            Context()
            {
                if (!device)
                {
                    throw SdlError{"SDL_CreateGPUDevice"};
                }
            }
        };

        // All windows on the main thread share one device and SDL event queue.
        auto acquireContext() -> std::shared_ptr<Context>
        {
            static std::weak_ptr<Context> current;
            auto context = current.lock();
            if (!context)
            {
                context = std::make_shared<Context>();
                current = context;
            }
            return context;
        }

        struct ReleaseWindow
        {
            SDL_GPUDevice* device;

            auto operator()(SDL_Window* window) const noexcept -> void
            {
                SDL_ReleaseWindowFromGPUDevice(device, window);
                SDL_DestroyWindow(window);
            }
        };

        auto createWindow(SDL_GPUDevice* device) -> std::unique_ptr<SDL_Window, ReleaseWindow>
        {
            constexpr Size initialSize{1280, 720};
            constexpr auto flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
            std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window{SDL_CreateWindow("fungl", initialSize.width, initialSize.height, flags),
                                                                             SDL_DestroyWindow};
            if (!window)
            {
                throw SdlError{"SDL_CreateWindow"};
            }
            if (!SDL_ClaimWindowForGPUDevice(device, window.get()))
            {
                throw SdlError{"SDL_ClaimWindowForGPUDevice"};
            }
            return {window.release(), ReleaseWindow{device}};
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

    struct Window::Surface
    {
        std::shared_ptr<detail::Context> context{detail::acquireContext()};
        std::unique_ptr<SDL_Window, detail::ReleaseWindow> window{detail::createWindow(context->device.get())};
        detail::Pipeline pipeline{detail::createPipeline(context->device.get(), window.get())};
        const SDL_WindowID id{SDL_GetWindowID(window.get())};
        Window& owner;
        Color frameColor{};
        std::vector<Triangle> frame;
        std::exception_ptr redrawError;
        bool redrawing{};
        bool closeRequested{};

        explicit Surface(Window& windowOwner) : owner{windowOwner}
        {
            if (!id)
            {
                throw detail::SdlError{"SDL_GetWindowID"};
            }
            context->windows.emplace(id, &owner);
            if (!SDL_AddEventWatch(watch, this))
            {
                context->windows.erase(id);
                throw detail::SdlError{"SDL_AddEventWatch"};
            }
        }

        ~Surface()
        {
            SDL_RemoveEventWatch(watch, this);
            context->windows.erase(id);
        }

        Surface(const Surface&) = delete;
        Surface(Surface&&) = delete;
        auto operator=(const Surface&) -> Surface& = delete;
        auto operator=(Surface&&) -> Surface& = delete;

        auto present() const -> void
        {
            detail::present(context->device.get(), window.get(), pipeline.get(), owner.getSize(), frameColor, frame);
        }

        // A modal resize can block SDL_PollEvent until the user lets go of the border.
        static auto SDLCALL watch(void* userdata, SDL_Event* event) noexcept -> bool
        {
            constexpr int synchronousRedraw = 1;
            if (event->type != SDL_EVENT_WINDOW_EXPOSED || event->window.data1 != synchronousRedraw || !SDL_IsMainThread())
            {
                return true;
            }

            auto& surface = *static_cast<Surface*>(userdata);
            if (event->window.windowID != surface.id || surface.redrawing || surface.closeRequested || surface.redrawError)
            {
                return true;
            }

            surface.redrawing = true;
            try
            {
                if (surface.owner.handlerEventWindow_)
                {
                    surface.owner.handlerEventWindow_(EventWindow{EventWindow::Type::RedrawRequested});
                }
                // Present once, reusing the last submitted frame if the handler didn't draw.
                if (!surface.closeRequested)
                {
                    surface.present();
                }
            }
            catch (...)
            {
                // Never unwind through SDL's C callback.
                surface.redrawError = std::current_exception();
            }
            surface.redrawing = false;
            return true;
        }
    };

    Window::Window() : surface_{std::make_unique<Surface>(*this)}
    {
    }

    Window::~Window() = default;

    auto Window::isOpen() const noexcept -> bool
    {
        return surface_ && !surface_->closeRequested;
    }

    auto Window::close() noexcept -> void
    {
        if (surface_ && surface_->redrawing)
        {
            surface_->closeRequested = true;
            return;
        }
        surface_.reset();
        events_.clear();
        triangles_.clear();
    }

    auto Window::getSize() const -> Size
    {
        Size size{};
        if (surface_ && !SDL_GetWindowSize(surface_->window.get(), &size.width, &size.height))
        {
            throw detail::SdlError{"SDL_GetWindowSize"};
        }
        return size;
    }

    auto Window::sendEvent(const Event& e) -> void
    {
        if (isOpen())
        {
            events_.push_back(e);
        }
    }

    auto Window::pollEvents() -> void
    {
        // Keep the registry alive if a synchronous redraw closes another window.
        const auto context = surface_->context;
        const auto& windows = context->windows;
        SDL_Event event{};
        while (SDL_PollEvent(&event))
        {
            if (event.type == SDL_EVENT_QUIT)
            {
                // SDL may also send a close request for the last window.
                constexpr auto isClose = [](const Event& e) { return std::get<EventWindow>(e).type == EventWindow::Type::Closed; };
                for (auto* window : windows | std::views::values)
                {
                    if (!std::ranges::any_of(window->events_, isClose))
                    {
                        window->sendEvent(EventWindow{EventWindow::Type::Closed});
                    }
                }
                continue;
            }

            const auto type = detail::windowEvent(event.type);
            if (type != EventWindow::Type::Unknown)
            {
                if (const auto it = windows.find(event.window.windowID); it != std::end(windows))
                {
                    it->second->sendEvent(EventWindow{type});
                }
            }
        }
    }

    auto Window::processEvents() -> void
    {
        if (!surface_ || surface_->redrawing)
        {
            return;
        }

        pollEvents();
        if (!surface_)
        {
            return;
        }

        // Closing the surface must not discard an exception from the same redraw.
        const auto redrawError = std::exchange(surface_->redrawError, {});
        if (surface_->closeRequested)
        {
            close();
        }
        if (redrawError)
        {
            std::rethrow_exception(redrawError);
        }

        // Callbacks may close the window or enqueue events for the next poll.
        for (const auto& pending : std::exchange(events_, {}))
        {
            const auto& e = std::get<EventWindow>(pending);
            if (handlerEventWindow_)
            {
                handlerEventWindow_(e);
            }
            else if (e.type == EventWindow::Type::Closed)
            {
                close();
            }
            if (!isOpen())
            {
                break;
            }
        }
    }

    auto Window::clear(Color color) noexcept -> void
    {
        clearColor_ = color;
        triangles_.clear();
    }

    auto Window::draw(const Triangle& triangle) -> void
    {
        if (isOpen())
        {
            triangles_.push_back(triangle);
        }
    }

    auto Window::display() -> void
    {
        if (isOpen())
        {
            // Keep submitted commands separate from the next frame under construction.
            surface_->frameColor = clearColor_;
            std::swap(surface_->frame, triangles_);
            triangles_.clear();
            if (!surface_->redrawing)
            {
                surface_->present();
#ifdef __EMSCRIPTEN__
                detail::funglWaitForFrame();
#endif
            }
        }
    }
}
