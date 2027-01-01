export module fungl.ui:accessible_state;

import std;

export extern "C++" namespace fungl::ui
{
    enum class AccessibleState : std::uint8_t
    {
        None = 0b00000000,
        Disabled = 0b00000001,
        Focused = 0b00000010,
        Checkable = 0b00000100,
        Checked = 0b00001000
    };
}
