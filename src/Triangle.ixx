export module fungl:triangle;

import std;
import :draw_list;
import :graphics;
import :outline;
import :point;

export namespace fungl
{
    struct Triangle
    {
        using Vertices = detail::Triangle;
        Vertices vertices{};
        Outline outline{};

        constexpr Triangle() noexcept = default;

        constexpr Triangle(Vertex a, Vertex b, Vertex c) noexcept : vertices{a, b, c}
        {
        }

        // Require a typed outline here so a braced fourth argument can still be a fill color.
        constexpr Triangle(Vertex a, Vertex b, Vertex c, std::same_as<Outline> auto border) noexcept : vertices{a, b, c}, outline{border}
        {
        }

        constexpr Triangle(Point a, Point b, Point c, Color color, Outline border = {}) noexcept
            : Triangle{Vertex{.x = a.x, .y = a.y, .color = color}, Vertex{.x = b.x, .y = b.y, .color = color},
                       Vertex{.x = c.x, .y = c.y, .color = color}, border}
        {
        }

        auto draw(DrawList& list) const -> void
        {
            if (outline.visible())
            {
                detail::drawOutlinedTriangle(list, vertices, outline);
                return;
            }

            list.triangles_.push_back(vertices);
        }
    };
}
