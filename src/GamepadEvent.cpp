module;

#include <SDL3/SDL.h>

module fungl:gamepad_event;

import std;
import :error;
import :event_gamepad;
import :gamepad_info;
import :gamepad_rumble;
import :input_state;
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

    [[nodiscard]] extern auto RumbleGamepad(SDL_Gamepad* gamepad, SDL_PropertiesID properties, GamepadRumble rumble) -> std::expected<void, Error>
    {
        const auto valid = [](float strength) { return strength >= 0.0F && strength <= 1.0F; };

        if (!valid(rumble.lowFrequency) || !valid(rumble.highFrequency))
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "Gamepad rumble strengths must be between zero and one"}};
        }

        // SDL caps timed effects at 65535 ms. Reject longer requests instead of silently shortening them.
        constexpr std::chrono::milliseconds maxDuration{65535};

        if (rumble.duration < std::chrono::milliseconds::zero() || rumble.duration > maxDuration)
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "Gamepad rumble duration must be between 0 and 65535 ms"}};
        }

        if (!SDL_GetBooleanProperty(properties, SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false))
        {
            return std::unexpected{Error{.code = ErrorCode::GamepadRumbleUnsupported, .message = "This gamepad does not support rumble"}};
        }

        // A zero timeout with nonzero motors would leave them running indefinitely.
        const auto duration = static_cast<Uint32>(rumble.duration.count());
        const auto motor = [duration](float strength) -> Uint16
        { return duration == 0 ? Uint16{} : static_cast<Uint16>(std::lround(double{strength} * std::numeric_limits<Uint16>::max())); };

        if (!SDL_RumbleGamepad(gamepad, motor(rumble.lowFrequency), motor(rumble.highFrequency), duration))
        {
            return SDLError(ErrorCode::GamepadRumbleFailed, "SDL_RumbleGamepad");
        }

        return {};
    }

    // An already held control need not send an event when we open the controller.
    extern auto ReadGamepad(InputState& input, std::uint32_t device, SDL_Gamepad* gamepad) -> void
    {
        using enum EventGamepad::Type;

        for (const auto index : std::views::iota(Uint8{}, static_cast<Uint8>(SDL_GAMEPAD_BUTTON_COUNT)))
        {
            if (SDL_GetGamepadButton(gamepad, static_cast<SDL_GamepadButton>(index)))
            {
                input.handleEvent(EventGamepad{.type = ButtonPressed, .device = device, .button = GamepadButton(index)});
            }
        }

        for (const auto index : std::views::iota(Uint8{}, static_cast<Uint8>(SDL_GAMEPAD_AXIS_COUNT)))
        {
            const auto value = SDL_GetGamepadAxis(gamepad, static_cast<SDL_GamepadAxis>(index));
            const auto axis = GamepadAxis(index);
            input.handleEvent(EventGamepad{.type = AxisMoved, .device = device, .axis = axis, .value = GamepadValue(axis, value)});
        }
    }

    [[nodiscard]] extern auto DescribeGamepad(std::uint32_t device, SDL_Gamepad* gamepad, SDL_PropertiesID properties) -> GamepadInfo
    {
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
