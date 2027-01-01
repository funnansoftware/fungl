export module fungl.ui:control_flags;

import std;

export extern "C++" namespace fungl::ui
{
    enum class ControlFlags : std::uint8_t
    {
        None = 0b00000000,
        Disabled = 0b00000001,
        Hidden = 0b00000010
    };
}
