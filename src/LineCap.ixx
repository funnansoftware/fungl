export module fungl:line_cap;

import std;

export namespace fungl
{
    enum class LineCap : std::uint8_t
    {
        Flat,
        Square,
        Round
    };
}
