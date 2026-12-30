export module fungl:stroke_units;

import std;

export namespace fungl
{
    enum class StrokeUnits : std::uint8_t
    {
        Local,
        Pixels
    };
}
