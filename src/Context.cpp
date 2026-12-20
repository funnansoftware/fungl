module;

#include <SDL3/SDL.h>

module fungl:context;

import std;
import :error;
import :renderer;
import :sdl_error;
import :video;
import :window;

namespace fungl
{
    struct Window::Context
    {
        using Device = std::unique_ptr<SDL_GPUDevice, decltype(&SDL_DestroyGPUDevice)>;

        detail::Video video;
        Device device;
        std::unordered_map<SDL_WindowID, Surface*> windows{};

        auto pollEvents() -> void;

        // All windows on the main thread share one device and SDL event queue.
        [[nodiscard]] static auto acquire() -> std::expected<std::shared_ptr<Context>, Error>
        {
            static std::weak_ptr<Context> current;

            if (auto context = current.lock())
            {
                return context;
            }

            auto video = detail::Video::create();

            if (!video)
            {
                return std::unexpected{std::move(video.error())};
            }

            Device device{SDL_CreateGPUDevice(detail::shaderFormats, false, nullptr), SDL_DestroyGPUDevice};

            if (!device)
            {
                return detail::sdlError(ErrorCode::DeviceCreationFailed, "SDL_CreateGPUDevice");
            }

            auto context = std::make_shared<Context>(std::move(*video), std::move(device));
            current = context;
            return context;
        }
    };
}
