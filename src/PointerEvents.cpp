module;

#include <SDL3/SDL.h>

module fungl:pointer_events;

import std;
import :event_mouse;
import :event_touch;
import :input_state;
import :size;

namespace fungl::detail
{
    namespace
    {
        [[nodiscard]] constexpr auto MouseButton(Uint8 button) noexcept -> EventMouse::Button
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

        [[nodiscard]] constexpr auto TouchType(SDL_EventType type) noexcept -> EventTouch::Type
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
    }

    extern auto ReadMouseButtons(InputState& input, SDL_MouseButtonFlags buttons) -> void
    {
        constexpr std::array<Uint8, 5> indices{SDL_BUTTON_LEFT, SDL_BUTTON_MIDDLE, SDL_BUTTON_RIGHT, SDL_BUTTON_X1, SDL_BUTTON_X2};

        for (const auto index : indices)
        {
            if ((buttons & SDL_BUTTON_MASK(index)) != 0)
            {
                input.handleEvent(EventMouse{.type = EventMouse::Type::ButtonPressed, .button = MouseButton(index)});
            }
        }
    }

    [[nodiscard]] extern auto MouseEvent(const SDL_Event& event) noexcept -> EventMouse
    {
        using enum EventMouse::Type;
        EventMouse result{};

        switch (event.type)
        {
            case SDL_EVENT_MOUSE_MOTION:
                result.type = Moved;
                result.device = event.motion.which;
                result.position = {.x = event.motion.x, .y = event.motion.y};
                result.delta = {.x = event.motion.xrel, .y = event.motion.yrel};
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP:
                result.type = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? ButtonPressed : ButtonReleased;
                result.device = event.button.which;
                result.position = {.x = event.button.x, .y = event.button.y};
                result.button = MouseButton(event.button.button);
                result.clicks = event.button.clicks;
                break;
            case SDL_EVENT_MOUSE_WHEEL:
            {
                const float direction = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.0F : 1.0F;
                result.type = WheelScrolled;
                result.device = event.wheel.which;
                result.position = {.x = event.wheel.mouse_x, .y = event.wheel.mouse_y};
                result.delta = {.x = direction * event.wheel.x, .y = direction * event.wheel.y};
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

        // Keep the pen's mouse stream usable. The corresponding pen touch is a duplicate.
        result.synthetic = result.device == SDL_TOUCH_MOUSEID;
        return result;
    }

    [[nodiscard]] extern auto TouchEvent(const SDL_TouchFingerEvent& event, Size size) noexcept -> EventTouch
    {
        const auto width = static_cast<float>(size.width);
        const auto height = static_cast<float>(size.height);
        return {
            .type = TouchType(event.type),
            .device = event.touchID,
            .finger = event.fingerID,
            .position = {.x = event.x * width, .y = event.y * height},
            .delta = {.x = event.dx * width, .y = event.dy * height},
            .pressure = event.pressure,
            .synthetic = event.touchID == SDL_MOUSE_TOUCHID || event.touchID == SDL_PEN_TOUCHID,
        };
    }
}
