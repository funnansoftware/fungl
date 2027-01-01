export module fungl.ui:role;

import std;

export extern "C++" namespace fungl::ui
{
    enum class Role : std::uint8_t
    {
        Label,
        Button,
        ToggleButton,
        Group,
        RadioGroup,
        RadioButton
    };
}
