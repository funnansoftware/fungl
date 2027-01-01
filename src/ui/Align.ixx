export module fungl.ui:align;

import std;

export extern "C++" namespace fungl::ui
{
    enum class Align : std::uint8_t
    {
        Start,
        Center,
        End
    };
}
