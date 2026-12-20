export module fungl:vertex;

import :color;

export namespace fungl
{
    struct Vertex
    {
        float x{};
        float y{};
        Color color{1.0f, 1.0f, 1.0f};
    };
}
