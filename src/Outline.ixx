export module fungl:outline;

import std;
import :draw_list;
import :graphics;

export namespace fungl
{
    struct Outline
    {
        Color color{};
        float thickness{};

        [[nodiscard]] constexpr auto visible() const noexcept -> bool
        {
            return thickness > 0 && std::isfinite(thickness) && color.a > 0;
        }
    };
}

namespace fungl::detail
{
    struct OutlinePoint;

    extern auto DrawOutlineEdge(DrawList& list, OutlinePoint start, OutlinePoint end, Color color) -> void;
    extern auto DrawOutlinedTriangle(DrawList& list, const Triangle& vertices, Outline outline) -> void;
}
