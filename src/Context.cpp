module;

#include <SDL3/SDL.h>

module fungl:context;

import std;
import :error;
import :events;
import :input_state;
import :renderer;
import :sdl_deleter;
import :sdl_error;
import :video;
import :render_window;

namespace fungl::detail
{
    struct Context
    {
        using Surface = RenderWindow::Surface;
        using Device = std::unique_ptr<SDL_GPUDevice, SDLDeleter<SDL_DestroyGPUDevice>>;
        using Gamepad = std::unique_ptr<SDL_Gamepad, SDLDeleter<SDL_CloseGamepad>>;
        using Cursor = std::unique_ptr<SDL_Cursor, SDLDeleter<SDL_DestroyCursor>>;

        Video video;
        Device device;
        Cursor cursor;
        SDL_WindowID captureOwner{};
        std::unordered_map<SDL_WindowID, Surface*> windows;
        std::unordered_map<SDL_JoystickID, Gamepad> gamepads;
        // Follow SDL's event order even while no window receives controller input.
        InputState gamepadInput;
        SDL_WindowID focused{};
        bool scanGamepads{};
        SDL_WindowID unhandledOwner{};
        std::shared_ptr<RenderWindow::UnhandledEventHandler> unhandledHandler;

        [[nodiscard]] auto pumpEvents(std::optional<std::chrono::milliseconds> timeout) -> std::expected<bool, Error>;
        [[nodiscard]] auto routeEvent(const SDL_Event& event) -> std::expected<void, Error>;
        [[nodiscard]] auto connectExistingGamepads() -> std::expected<void, Error>;
        [[nodiscard]] auto routeGamepad(EventGamepad event) -> std::expected<void, Error>;
        [[nodiscard]] auto routeResize(SDL_WindowID id) const -> std::expected<void, Error>;
        auto routeFocus(const SDL_WindowEvent& event) -> void;
        auto routeDrop(const SDL_DropEvent& event) const -> void;
        auto routeLifecycle(const SDL_UserEvent& event) -> void;
        auto routeText(const SDL_TextInputEvent& event) const -> void;
        auto routeTextEditing(const SDL_TextEditingEvent& event) const -> void;
        [[nodiscard]] auto routeUnhandled(const SDL_Event& event) const -> std::expected<void, Error>;
        auto requestQuit() -> void;
        [[nodiscard]] auto findWindow(SDL_WindowID id) const -> Surface*;

        // Windows, render textures and uploaded textures share one device on the main thread.
        [[nodiscard]] static auto acquire() -> std::expected<std::shared_ptr<Context>, Error>
        {
            static std::weak_ptr<Context> current;

            if (auto context = current.lock())
            {
                return context;
            }

            const bool hostUsesGamepads = SDL_WasInit(SDL_INIT_GAMEPAD) != 0;
            auto video = Video::create();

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
            Device device{SDL_CreateGPUDevice(ShaderFormats, validate, nullptr)};

            if (!device)
            {
                return SDLError(ErrorCode::DeviceCreationFailed, "SDL_CreateGPUDevice");
            }

            auto context = std::make_shared<Context>(std::move(*video), std::move(device));
            context->scanGamepads = hostUsesGamepads;
            current = context;
            return context;
        }
    };
}
