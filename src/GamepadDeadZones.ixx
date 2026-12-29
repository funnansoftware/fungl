export module fungl:gamepad_dead_zones;

export namespace fungl
{
    // Normalized thresholds in [0, 1). Sticks use a radius, triggers use travel.
    // A zero threshold preserves the original readings.
    struct GamepadDeadZones
    {
        float leftStick{};
        float rightStick{};
        float leftTrigger{};
        float rightTrigger{};

        constexpr auto operator==(const GamepadDeadZones&) const noexcept -> bool = default;
    };
}
