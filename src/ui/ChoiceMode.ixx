export module fungl.ui:choice_mode;

import std;

export extern "C++" namespace fungl::ui
{
    enum class ChoiceMode : std::uint8_t
    {
        Buttons,
        Radio
    };
}
