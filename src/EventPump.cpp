module;

#include <SDL3/SDL.h>

module fungl;

import std;
import :context;
import :gamepad_event;
import :keyboard_event;
import :pointer_events;
import :sdl_error;
import :surface;

namespace fungl
{
    auto Window::Context::findWindow(SDL_WindowID id) const -> Surface*
    {
        const auto it = windows.find(id);
        return it == std::end(windows) || it->second->closeRequested ? nullptr : it->second;
    }

    auto Window::Context::routeGamepad(EventGamepad event) -> std::expected<void, Error>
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
            Gamepad gamepad{SDL_OpenGamepad(event.device), SDL_CloseGamepad};

            if (!gamepad)
            {
                auto error = detail::sdlError(ErrorCode::GamepadOpenFailed, "SDL_OpenGamepad");

                // A controller can disappear before its connection event is polled.
                if (!SDL_IsGamepad(event.device))
                {
                    return {};
                }

                return error;
            }

            gamepads.emplace(event.device, std::move(gamepad));
        }
        else if (event.type == Disconnected && !gamepads.erase(event.device))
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

    auto Window::Context::pollEvents() -> std::expected<void, Error>
    {
        // A host that initialized gamepads before fungl may have consumed the initial connection events.
        if (std::exchange(scanGamepads, false))
        {
            using DeviceList = std::unique_ptr<SDL_JoystickID[], decltype(&SDL_free)>;
            const DeviceList devices{SDL_GetGamepads(nullptr), SDL_free};

            if (!devices)
            {
                return detail::sdlError(ErrorCode::GamepadOpenFailed, "SDL_GetGamepads");
            }

            for (std::size_t i = 0; devices[i] != 0; ++i)
            {
                if (auto result = routeGamepad({EventGamepad::Type::Connected, devices[i]}); !result)
                {
                    return result;
                }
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
                    // SDL may also send a close request for the last window.
                    for (auto* target : windows | std::views::values)
                    {
                        if (!std::ranges::any_of(target->events, detail::isCloseRequest))
                        {
                            target->events.emplace_back(EventWindow{EventWindow::Type::Closed});
                        }
                    }

                    break;
                case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                    enqueue(event.window.windowID, EventWindow{EventWindow::Type::Closed});
                    break;
                case SDL_EVENT_WINDOW_RESIZED:
                    enqueue(event.window.windowID, EventWindow{EventWindow::Type::Resized});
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
                    enqueue(event.window.windowID, detail::mouseEvent(event));
                    break;
                case SDL_EVENT_MOUSE_MOTION:
                    enqueue(event.motion.windowID, detail::mouseEvent(event));
                    break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                case SDL_EVENT_MOUSE_BUTTON_UP:
                    enqueue(event.button.windowID, detail::mouseEvent(event));
                    break;
                case SDL_EVENT_MOUSE_WHEEL:
                    enqueue(event.wheel.windowID, detail::mouseEvent(event));
                    break;
                case SDL_EVENT_KEY_DOWN:
                case SDL_EVENT_KEY_UP:
                    enqueue(event.key.windowID, detail::keyboardEvent(event.key));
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

                        target->events.emplace_back(detail::touchEvent(event.tfinger, *dimensions));
                    }

                    break;
                case SDL_EVENT_GAMEPAD_ADDED:
                case SDL_EVENT_GAMEPAD_REMOVED:
                case SDL_EVENT_GAMEPAD_REMAPPED:
                case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
                case SDL_EVENT_GAMEPAD_BUTTON_UP:
                case SDL_EVENT_GAMEPAD_AXIS_MOTION:
                    if (auto result = routeGamepad(detail::gamepadEvent(event)); !result)
                    {
                        return result;
                    }

                    break;
                default:
                    break;
            }
        }

        return {};
    }
}
