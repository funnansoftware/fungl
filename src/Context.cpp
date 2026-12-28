module;

#include <SDL3/SDL.h>

module fungl:context;

import std;
import :error;
import :events;
import :renderer;
import :sdl_deleter;
import :sdl_error;
import :video;
import :window;

namespace fungl
{
    struct Window::Context
    {
        using Device = std::unique_ptr<SDL_GPUDevice, detail::SDLDeleter<SDL_DestroyGPUDevice>>;
        using Gamepad = std::unique_ptr<SDL_Gamepad, detail::SDLDeleter<SDL_CloseGamepad>>;

        detail::Video video;
        Device device;
        std::unordered_map<SDL_WindowID, Surface*> windows;
        std::unordered_map<SDL_JoystickID, Gamepad> gamepads;
        SDL_WindowID focused{};
        bool scanGamepads{};

        [[nodiscard]] auto pollEvents() -> std::expected<void, Error>;
        [[nodiscard]] auto connectExistingGamepads() -> std::expected<void, Error>;
        [[nodiscard]] auto routeGamepad(EventGamepad event) -> std::expected<void, Error>;
        [[nodiscard]] auto routeResize(SDL_WindowID id) const -> std::expected<void, Error>;
        auto routeText(const SDL_TextInputEvent& event) const -> void;
        // Ignores events that report no window state.
        auto routeWindowState(const SDL_Event& event) const -> void;
        auto requestQuit() -> void;
        [[nodiscard]] auto findWindow(SDL_WindowID id) const -> Surface*;

        // All windows on the main thread share one device and SDL event queue.
        [[nodiscard]] static auto acquire() -> std::expected<std::shared_ptr<Context>, Error>
        {
            static std::weak_ptr<Context> current;

            if (auto context = current.lock())
            {
                return context;
            }

            const bool hostUsesGamepads = SDL_WasInit(SDL_INIT_GAMEPAD) != 0;
            auto video = detail::Video::create();

            if (!video)
            {
                return std::unexpected{std::move(video.error())};
            }

            // Debug builds check graphics API use. SDL continues without the driver's validation layers if they are not installed.
#ifdef NDEBUG
            constexpr bool validate = false;
#else
            constexpr bool validate = true;
#endif
            Device device{SDL_CreateGPUDevice(detail::ShaderFormats, validate, nullptr)};

            if (!device)
            {
                return detail::SDLError(ErrorCode::DeviceCreationFailed, "SDL_CreateGPUDevice");
            }

            auto context = std::make_shared<Context>(std::move(*video), std::move(device));
            context->scanGamepads = hostUsesGamepads;
            current = context;
            return context;
        }
    };
}
