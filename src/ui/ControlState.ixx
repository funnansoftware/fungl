export module fungl.ui:control_state;

import std;
import fungl;

export extern "C++" namespace fungl::ui
{
    enum class ControlState : std::uint8_t
    {
        None = 0b00000000,
        Hovered = 0b00000001,
        Pressed = 0b00000010,
        Focused = 0b00000100,
        Checked = 0b00001000,
        Disabled = 0b00010000
    };
}
