export module fungl:graphics;

import std;

export namespace fungl
{
    struct Size
    {
        int width{};
        int height{};
    };

    // RGBA components range from 0 to 1.
    struct Color
    {
        float r{};
        float g{};
        float b{};
        float a{1.0f};
    };

    // Positions are in window coordinates, measured from the top left.
    struct Vertex
    {
        float x{};
        float y{};
        Color color{1.0f, 1.0f, 1.0f};
    };

    using Triangle = std::array<Vertex, 3>;
}
