module;

#include <SDL3/SDL.h>

module fungl;
import std;
import :renderer;

namespace fungl
{
    namespace detail
    {
        struct Video
        {
            Video()
            {
                if (!SDL_InitSubSystem(SDL_INIT_VIDEO))
                {
                    throw sdlError("SDL_InitSubSystem");
                }
            }

            ~Video()
            {
                SDL_QuitSubSystem(SDL_INIT_VIDEO);
            }
        };

        struct Context
        {
            Video video;
            std::unique_ptr<SDL_GPUDevice, decltype(&SDL_DestroyGPUDevice)> device{
                SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXIL, false, nullptr), SDL_DestroyGPUDevice};
            std::unordered_map<SDL_WindowID, Window*> windows;

            Context()
            {
                if (!device)
                {
                    throw sdlError("SDL_CreateGPUDevice");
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
            const auto flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
            std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window{SDL_CreateWindow("fungl", 1280, 720, flags), SDL_DestroyWindow};
            if (!window)
            {
                throw sdlError("SDL_CreateWindow");
            }
            if (!SDL_ClaimWindowForGPUDevice(device, window.get()))
            {
                throw sdlError("SDL_ClaimWindowForGPUDevice");
            }
            return {window.release(), ReleaseWindow{device}};
        }

        auto windowEvent(Uint32 type) -> EventWindow::Type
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
        SDL_WindowID id{SDL_GetWindowID(window.get())};

        explicit Surface(Window& owner)
        {
            if (!id)
            {
                throw detail::sdlError("SDL_GetWindowID");
            }
            context->windows.emplace(id, &owner);
        }

        ~Surface()
        {
            context->windows.erase(id);
        }
    };

    Window::Window() : surface_{std::make_unique<Surface>(*this)}
    {
    }

    Window::~Window() = default;

    auto Window::isOpen() const -> bool
    {
        return surface_ != nullptr;
    }

    auto Window::close() -> void
    {
        surface_.reset();
        events_.clear();
        triangles_.clear();
    }

    auto Window::getSize() const -> Size
    {
        Size size{};
        if (surface_ && !SDL_GetWindowSize(surface_->window.get(), &size.width, &size.height))
        {
            throw detail::sdlError("SDL_GetWindowSize");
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

    auto Window::processEvents() -> void
    {
        if (!isOpen())
        {
            return;
        }

        const auto& windows = surface_->context->windows;
        SDL_Event event{};
        while (SDL_PollEvent(&event))
        {
            if (event.type == SDL_EVENT_QUIT)
            {
                // SDL may also send a close request for the last window.
                for (auto* window : windows | std::views::values)
                {
                    const auto isClose = [](const Event& e) { return std::get<EventWindow>(e).type == EventWindow::Type::Closed; };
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

    auto Window::clear(Color color) -> void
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
        if (surface_)
        {
            detail::present(surface_->context->device.get(), surface_->window.get(), surface_->pipeline.get(), getSize(), clearColor_, triangles_);
            triangles_.clear();
        }
    }
}
