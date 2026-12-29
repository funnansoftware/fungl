export module fungl:gamepad_info;

import std;
import :event_gamepad;

export namespace fungl
{
    // An owned snapshot of the current mapping, including controls at rest.
    struct GamepadInfo
    {
        std::uint32_t device{};
        std::string name;
        std::vector<EventGamepad::Button> buttons;
        std::vector<EventGamepad::Axis> axes;
        bool rumble{};
        bool triggerRumble{};

        [[nodiscard]] auto hasButton(EventGamepad::Button button) const noexcept -> bool
        {
            return std::ranges::contains(buttons, button);
        }

        [[nodiscard]] auto hasAxis(EventGamepad::Axis axis) const noexcept -> bool
        {
            return std::ranges::contains(axes, axis);
        }
    };
}
