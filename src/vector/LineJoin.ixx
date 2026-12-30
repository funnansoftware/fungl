export module fungl.vector:line_join;

import std;

export extern "C++" namespace fungl::vector
{
    enum class LineJoin : std::uint8_t
    {
        Miter,
        Bevel,
        Round
    };
}
