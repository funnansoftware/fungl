module;

#include <SDL3/SDL.h>

module fungl:gamepad_event;

import std;
import :error;
import :event_gamepad;
import :gamepad_info;
import :sdl_error;

namespace fungl::detail
{
    namespace
    {
        [[nodiscard]] constexpr auto GamepadButton(Uint8 button) noexcept -> EventGamepad::Button
        {
            using enum EventGamepad::Button;

            switch (button)
            {
                case SDL_GAMEPAD_BUTTON_SOUTH:
                    return South;
                case SDL_GAMEPAD_BUTTON_EAST:
                    return East;
                case SDL_GAMEPAD_BUTTON_WEST:
                    return West;
                case SDL_GAMEPAD_BUTTON_NORTH:
                    return North;
                case SDL_GAMEPAD_BUTTON_BACK:
                    return Back;
                case SDL_GAMEPAD_BUTTON_GUIDE:
                    return Guide;
                case SDL_GAMEPAD_BUTTON_START:
                    return Start;
                case SDL_GAMEPAD_BUTTON_LEFT_STICK:
                    return LeftStick;
                case SDL_GAMEPAD_BUTTON_RIGHT_STICK:
                    return RightStick;
                case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
                    return LeftShoulder;
                case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
                    return RightShoulder;
                case SDL_GAMEPAD_BUTTON_DPAD_UP:
                    return DPadUp;
                case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
                    return DPadDown;
                case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
                    return DPadLeft;
                case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
                    return DPadRight;
                case SDL_GAMEPAD_BUTTON_MISC1:
                    return Misc1;
                case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1:
                    return RightPaddle1;
                case SDL_GAMEPAD_BUTTON_LEFT_PADDLE1:
                    return LeftPaddle1;
                case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2:
                    return RightPaddle2;
                case SDL_GAMEPAD_BUTTON_LEFT_PADDLE2:
                    return LeftPaddle2;
                case SDL_GAMEPAD_BUTTON_TOUCHPAD:
                    return Touchpad;
                case SDL_GAMEPAD_BUTTON_MISC2:
                    return Misc2;
                case SDL_GAMEPAD_BUTTON_MISC3:
                    return Misc3;
                case SDL_GAMEPAD_BUTTON_MISC4:
                    return Misc4;
                case SDL_GAMEPAD_BUTTON_MISC5:
                    return Misc5;
                case SDL_GAMEPAD_BUTTON_MISC6:
                    return Misc6;
                default:
                    return Unknown;
            }
        }

        [[nodiscard]] constexpr auto GamepadAxis(Uint8 axis) noexcept -> EventGamepad::Axis
        {
            using enum EventGamepad::Axis;

            switch (axis)
            {
                case SDL_GAMEPAD_AXIS_LEFTX:
                    return LeftX;
                case SDL_GAMEPAD_AXIS_LEFTY:
                    return LeftY;
                case SDL_GAMEPAD_AXIS_RIGHTX:
                    return RightX;
                case SDL_GAMEPAD_AXIS_RIGHTY:
                    return RightY;
                case SDL_GAMEPAD_AXIS_LEFT_TRIGGER:
                    return LeftTrigger;
                case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER:
                    return RightTrigger;
                default:
                    return Unknown;
            }
        }

        [[nodiscard]] constexpr auto GamepadValue(EventGamepad::Axis axis, Sint16 value) noexcept -> float
        {
            if (value < 0)
            {
                using enum EventGamepad::Axis;
                return axis == LeftTrigger || axis == RightTrigger ? 0.0F : static_cast<float>(value) / -SDL_JOYSTICK_AXIS_MIN;
            }

            return static_cast<float>(value) / SDL_JOYSTICK_AXIS_MAX;
        }
    }

    [[nodiscard]] extern auto DescribeGamepad(SDL_Gamepad* gamepad, std::uint32_t device) -> std::expected<GamepadInfo, Error>
    {
        const auto properties = SDL_GetGamepadProperties(gamepad);

        if (properties == 0)
        {
            return SDLError(ErrorCode::GamepadQueryFailed, "SDL_GetGamepadProperties");
        }

        const auto* name = SDL_GetGamepadName(gamepad);
        GamepadInfo info{.device = device,
                         .name = name != nullptr ? name : "",
                         .buttons = {},
                         .axes = {},
                         .rumble = SDL_GetBooleanProperty(properties, SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false),
                         .triggerRumble = SDL_GetBooleanProperty(properties, SDL_PROP_GAMEPAD_CAP_TRIGGER_RUMBLE_BOOLEAN, false)};
        info.buttons.reserve(SDL_GAMEPAD_BUTTON_COUNT);
        info.axes.reserve(SDL_GAMEPAD_AXIS_COUNT);

        for (const auto index : std::views::iota(Uint8{}, static_cast<Uint8>(SDL_GAMEPAD_BUTTON_COUNT)))
        {
            const auto button = GamepadButton(index);

            if (button != EventGamepad::Button::Unknown && SDL_GamepadHasButton(gamepad, static_cast<SDL_GamepadButton>(index)))
            {
                info.buttons.push_back(button);
            }
        }

        for (const auto index : std::views::iota(Uint8{}, static_cast<Uint8>(SDL_GAMEPAD_AXIS_COUNT)))
        {
            const auto axis = GamepadAxis(index);

            if (axis != EventGamepad::Axis::Unknown && SDL_GamepadHasAxis(gamepad, static_cast<SDL_GamepadAxis>(index)))
            {
                info.axes.push_back(axis);
            }
        }

        return info;
    }

    [[nodiscard]] extern auto GamepadEvent(const SDL_Event& event) noexcept -> EventGamepad
    {
        using enum EventGamepad::Type;

        switch (event.type)
        {
            case SDL_EVENT_GAMEPAD_ADDED:
                return {.type = Connected, .device = event.gdevice.which};
            case SDL_EVENT_GAMEPAD_REMOVED:
                return {.type = Disconnected, .device = event.gdevice.which};
            case SDL_EVENT_GAMEPAD_REMAPPED:
                return {.type = Remapped, .device = event.gdevice.which};
            case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
                return {.type = ButtonPressed, .device = event.gbutton.which, .button = GamepadButton(event.gbutton.button)};
            case SDL_EVENT_GAMEPAD_BUTTON_UP:
                return {.type = ButtonReleased, .device = event.gbutton.which, .button = GamepadButton(event.gbutton.button)};
            case SDL_EVENT_GAMEPAD_AXIS_MOTION:
            {
                const auto axis = GamepadAxis(event.gaxis.axis);
                return {.type = AxisMoved, .device = event.gaxis.which, .axis = axis, .value = GamepadValue(axis, event.gaxis.value)};
            }

            default:
                return {};
        }
    }
}
