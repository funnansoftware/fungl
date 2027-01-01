export module fungl.ui:paint_kind;

import std;

export extern "C++" namespace fungl::ui
{
    enum class PaintKind : std::uint8_t
    {
        Panel,
        Label,
        Button,
        Toggle,
        ChoiceItem
    };
}
