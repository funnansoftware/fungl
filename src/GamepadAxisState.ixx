export module fungl:gamepad_axis_state;

import :event_gamepad;

export namespace fungl
{
    struct GamepadAxisState
    {
        EventGamepad::Axis axis{EventGamepad::Axis::Unknown};
        float value{};

        constexpr auto operator==(const GamepadAxisState&) const noexcept -> bool = default;
    };
}
