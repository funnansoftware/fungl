module;

#include <SDL3/SDL.h>

module fungl:pointer_events;

import std;
import :event_mouse;
import :event_touch;
import :size;

namespace fungl::detail
{
    [[nodiscard]] constexpr auto mouseButton(Uint8 button) noexcept -> EventMouse::Button
    {
        using enum EventMouse::Button;

        switch (button)
        {
            case SDL_BUTTON_LEFT:
                return Left;
            case SDL_BUTTON_MIDDLE:
                return Middle;
            case SDL_BUTTON_RIGHT:
                return Right;
            case SDL_BUTTON_X1:
                return X1;
            case SDL_BUTTON_X2:
                return X2;
            default:
                return Unknown;
        }
    }

    [[nodiscard]] auto mouseEvent(const SDL_Event& event) noexcept -> EventMouse
    {
        using enum EventMouse::Type;
        EventMouse result{};

        switch (event.type)
        {
            case SDL_EVENT_MOUSE_MOTION:
                result.type = Moved;
                result.device = event.motion.which;
                result.position = {event.motion.x, event.motion.y};
                result.delta = {event.motion.xrel, event.motion.yrel};
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP:
                result.type = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? ButtonPressed : ButtonReleased;
                result.device = event.button.which;
                result.position = {event.button.x, event.button.y};
                result.button = mouseButton(event.button.button);
                result.clicks = event.button.clicks;
                break;
            case SDL_EVENT_MOUSE_WHEEL:
            {
                const float direction = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.0f : 1.0f;
                result.type = WheelScrolled;
                result.device = event.wheel.which;
                result.position = {event.wheel.mouse_x, event.wheel.mouse_y};
                result.delta = {direction * event.wheel.x, direction * event.wheel.y};
                break;
            }

            case SDL_EVENT_WINDOW_MOUSE_ENTER:
                result.type = Entered;
                break;
            case SDL_EVENT_WINDOW_MOUSE_LEAVE:
                result.type = Left;
                break;
            default:
                std::unreachable();
        }

        result.synthetic = result.device == SDL_TOUCH_MOUSEID || result.device == SDL_PEN_MOUSEID;
        return result;
    }

    [[nodiscard]] constexpr auto touchType(SDL_EventType type) noexcept -> EventTouch::Type
    {
        using enum EventTouch::Type;

        switch (type)
        {
            case SDL_EVENT_FINGER_DOWN:
                return Pressed;
            case SDL_EVENT_FINGER_MOTION:
                return Moved;
            case SDL_EVENT_FINGER_UP:
                return Released;
            case SDL_EVENT_FINGER_CANCELED:
                return Canceled;
            default:
                std::unreachable();
        }
    }

    [[nodiscard]] auto touchEvent(const SDL_TouchFingerEvent& event, Size size) noexcept -> EventTouch
    {
        const auto width = static_cast<float>(size.width);
        const auto height = static_cast<float>(size.height);
        return {
            .type = touchType(event.type),
            .device = event.touchID,
            .finger = event.fingerID,
            .position = {event.x * width, event.y * height},
            .delta = {event.dx * width, event.dy * height},
            .pressure = event.pressure,
            .synthetic = event.touchID == SDL_MOUSE_TOUCHID || event.touchID == SDL_PEN_TOUCHID,
        };
    }
}
