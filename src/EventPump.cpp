module;

#include <SDL3/SDL.h>

module fungl;

import std;
import :context;
import :gamepad_event;
import :keyboard_event;
import :pointer_events;
import :sdl_deleter;
import :sdl_error;
import :surface;

namespace fungl
{
    namespace
    {
        [[nodiscard]] auto WindowStateType(Uint32 type) noexcept -> std::optional<EventWindow::Type>
        {
            using enum EventWindow::Type;

            switch (type)
            {
                case SDL_EVENT_WINDOW_MINIMIZED:
                    return Minimized;
                case SDL_EVENT_WINDOW_MAXIMIZED:
                    return Maximized;
                case SDL_EVENT_WINDOW_RESTORED:
                    return Restored;
                case SDL_EVENT_WINDOW_SHOWN:
                    return Shown;
                case SDL_EVENT_WINDOW_HIDDEN:
                    return Hidden;
                case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
                    return EnteredFullscreen;
                case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
                    return LeftFullscreen;
                case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
                    return ScaleChanged;
                case SDL_EVENT_WINDOW_SAFE_AREA_CHANGED:
                    return SafeAreaChanged;
                default:
                    return std::nullopt;
            }
        }
    }

    auto detail::Context::findWindow(SDL_WindowID id) const -> Surface*
    {
        const auto it = windows.find(id);
        return it == std::end(windows) || it->second->closeRequested ? nullptr : it->second;
    }

    auto detail::Context::routeGamepad(EventGamepad event) -> std::expected<void, Error>
    {
        using enum EventGamepad::Type;

        if (event.type == ButtonPressed || event.type == ButtonReleased || event.type == AxisMoved)
        {
            if (auto* target = findWindow(focused))
            {
                target->events.emplace_back(event);
            }

            return {};
        }

        if (event.type == Connected)
        {
            if (gamepads.contains(event.device))
            {
                return {};
            }

            // SDL only reports button and axis changes for open controllers.
            Gamepad gamepad{SDL_OpenGamepad(event.device)};

            if (!gamepad)
            {
                auto error = detail::SDLError(ErrorCode::GamepadOpenFailed, "SDL_OpenGamepad");

                // A controller can disappear before its connection event is polled.
                if (!SDL_IsGamepad(event.device))
                {
                    return {};
                }

                return error;
            }

            gamepads.emplace(event.device, std::move(gamepad));
        }
        else if (event.type == Disconnected && gamepads.erase(event.device) == 0)
        {
            return {};
        }

        for (auto* target : windows | std::views::values)
        {
            if (!target->closeRequested)
            {
                target->events.emplace_back(event);
            }
        }

        return {};
    }

    auto detail::Context::connectExistingGamepads() -> std::expected<void, Error>
    {
        int count{};
        const std::unique_ptr<SDL_JoystickID, detail::SDLDeleter<SDL_free>> devices{SDL_GetGamepads(&count)};

        if (!devices)
        {
            return detail::SDLError(ErrorCode::GamepadOpenFailed, "SDL_GetGamepads");
        }

        for (const auto id : std::span{devices.get(), static_cast<std::size_t>(count)})
        {
            if (auto result = routeGamepad({.type = EventGamepad::Type::Connected, .device = id}); !result)
            {
                return result;
            }
        }

        return {};
    }

    auto detail::Context::requestQuit() -> void
    {
        // SDL may also send a close request for the last window.
        for (auto* target : windows | std::views::values)
        {
            if (!std::ranges::any_of(target->events, detail::IsCloseRequest))
            {
                target->events.emplace_back(EventWindow{EventWindow::Type::Closed});
            }
        }
    }

    auto detail::Context::routeResize(SDL_WindowID id) const -> std::expected<void, Error>
    {
        if (auto* target = findWindow(id))
        {
            // Refresh the root and the active stack before dispatching resize callbacks.
            if (auto dimensions = target->size(); !dimensions)
            {
                return std::unexpected{std::move(dimensions.error())};
            }

            target->events.emplace_back(EventWindow{EventWindow::Type::Resized});
        }

        return {};
    }

    auto detail::Context::routeText(const SDL_TextInputEvent& event) const -> void
    {
        // SDL owns these bytes only for the duration of the event.
        if (auto* target = findWindow(event.windowID); target != nullptr && event.text != nullptr)
        {
            target->events.emplace_back(EventText{.text = event.text});
        }
    }

    auto detail::Context::routeWindowState(const SDL_Event& event) const -> void
    {
        const auto type = WindowStateType(event.type);

        if (!type)
        {
            return;
        }

        if (auto* target = findWindow(event.window.windowID))
        {
            target->events.emplace_back(EventWindow{*type});
        }
    }

    auto detail::Context::pollEvents() -> std::expected<void, Error>
    {
        // A host that initialized gamepads before fungl may have consumed the initial connection events.
        if (std::exchange(scanGamepads, false))
        {
            if (auto result = connectExistingGamepads(); !result)
            {
                return result;
            }
        }

        const auto enqueue = [this](SDL_WindowID id, const Event& event)
        {
            if (auto* target = findWindow(id))
            {
                target->events.push_back(event);
            }
        };

        SDL_Event event{};

        while (SDL_PollEvent(&event))
        {
            switch (event.type)
            {
                case SDL_EVENT_QUIT:
                    requestQuit();
                    break;
                case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                    enqueue(event.window.windowID, EventWindow{EventWindow::Type::Closed});
                    break;
                case SDL_EVENT_WINDOW_RESIZED:
                    if (auto result = routeResize(event.window.windowID); !result)
                    {
                        return result;
                    }

                    break;
                case SDL_EVENT_WINDOW_FOCUS_GAINED:
                    // Track focus in queue order, even if several switches happened before polling.
                    focused = event.window.windowID;
                    enqueue(focused, EventWindow{EventWindow::Type::Focused});
                    break;
                case SDL_EVENT_WINDOW_FOCUS_LOST:
                    if (focused == event.window.windowID)
                    {
                        focused = 0;
                    }

                    enqueue(event.window.windowID, EventWindow{EventWindow::Type::LostFocus});
                    break;
                case SDL_EVENT_WINDOW_MOUSE_ENTER:
                case SDL_EVENT_WINDOW_MOUSE_LEAVE:
                    enqueue(event.window.windowID, detail::MouseEvent(event));
                    break;
                case SDL_EVENT_MOUSE_MOTION:
                    enqueue(event.motion.windowID, detail::MouseEvent(event));
                    break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                case SDL_EVENT_MOUSE_BUTTON_UP:
                    enqueue(event.button.windowID, detail::MouseEvent(event));
                    break;
                case SDL_EVENT_MOUSE_WHEEL:
                    enqueue(event.wheel.windowID, detail::MouseEvent(event));
                    break;
                case SDL_EVENT_KEY_DOWN:
                case SDL_EVENT_KEY_UP:
                    enqueue(event.key.windowID, detail::KeyboardEvent(event.key));
                    break;
                case SDL_EVENT_TEXT_INPUT:
                    routeText(event.text);
                    break;
                case SDL_EVENT_FINGER_DOWN:
                case SDL_EVENT_FINGER_MOTION:
                case SDL_EVENT_FINGER_UP:
                case SDL_EVENT_FINGER_CANCELED:
                    if (auto* target = findWindow(event.tfinger.windowID))
                    {
                        auto dimensions = target->size();

                        if (!dimensions)
                        {
                            return std::unexpected{std::move(dimensions.error())};
                        }

                        target->events.emplace_back(detail::TouchEvent(event.tfinger, *dimensions));
                    }

                    break;
                case SDL_EVENT_GAMEPAD_ADDED:
                case SDL_EVENT_GAMEPAD_REMOVED:
                case SDL_EVENT_GAMEPAD_REMAPPED:
                case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
                case SDL_EVENT_GAMEPAD_BUTTON_UP:
                case SDL_EVENT_GAMEPAD_AXIS_MOTION:
                    if (auto result = routeGamepad(detail::GamepadEvent(event)); !result)
                    {
                        return result;
                    }

                    break;
                default:
                    routeWindowState(event);
                    break;
            }
        }

        return {};
    }
}
