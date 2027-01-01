export module fungl:cursor_shape;

import std;

export namespace fungl
{
    enum class CursorShape : std::uint8_t
    {
        Default,
        Text,
        Wait,
        Crosshair,
        Progress,
        ResizeNorthwestSoutheast,
        ResizeNortheastSouthwest,
        ResizeHorizontal,
        ResizeVertical,
        Move,
        NotAllowed,
        Pointer
    };
}
