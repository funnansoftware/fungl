export module fungl:triangle;

import std;
import :draw_list;
import :graphics;
import :point;

export namespace fungl
{
    struct Triangle
    {
        using Vertices = detail::Triangle;
        Vertices vertices{};

        constexpr Triangle() noexcept = default;

        constexpr Triangle(Vertex a, Vertex b, Vertex c) noexcept : vertices{a, b, c}
        {
        }

        constexpr Triangle(Point a, Point b, Point c, Color color) noexcept
            : Triangle{Vertex{a.x, a.y, color}, Vertex{b.x, b.y, color}, Vertex{c.x, c.y, color}}
        {
        }

        auto draw(DrawList& list) const -> void
        {
            list.triangles_.push_back(vertices);
        }
    };
}
