export module fungl:vertex;

import :color;
import :point;

export namespace fungl
{
    struct Vertex
    {
        float x{};
        float y{};
        Color color{.r = 1.0F, .g = 1.0F, .b = 1.0F};
        Point texCoord{};
    };
}
