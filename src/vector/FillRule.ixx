export module fungl.vector:fill_rule;

import std;

export extern "C++" namespace fungl::vector
{
    enum class FillRule : std::uint8_t
    {
        NonZero,
        EvenOdd
    };
}
