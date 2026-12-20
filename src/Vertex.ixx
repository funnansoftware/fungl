export module fungl:vertex;

import :color;
import :point;

export namespace fungl
{
    struct Vertex
    {
        float x{};
        float y{};
        Color color{1.0f, 1.0f, 1.0f};
        Point texCoord{};
    };
}
