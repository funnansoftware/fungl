export module fungl:outline;

import std;
import :draw_list;
import :graphics;
import :point;

export namespace fungl
{
    struct Outline
    {
        Color color{};
        float thickness{};

        [[nodiscard]] auto visible() const noexcept -> bool
        {
            return thickness > 0 && std::isfinite(thickness) && color.a > 0;
        }
    };
}

namespace fungl::detail
{
    auto drawOutlineEdge(DrawList& list, Point a, Point b, Point innerA, Point innerB, Color color) -> void;
    auto drawOutlinedTriangle(DrawList& list, const Triangle& vertices, Outline outline) -> void;
}
