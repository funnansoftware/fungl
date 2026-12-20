module fungl;

import std;
import :outline;
import :outline_point;

namespace fungl::detail
{
    auto DrawOutlineEdge(DrawList& list, OutlinePoint start, OutlinePoint end, Color color) -> void
    {
        list.draw(fungl::Triangle{start.outer, end.outer, end.inner, color});

        if (start.inner.x != end.inner.x || start.inner.y != end.inner.y)
        {
            list.draw(fungl::Triangle{start.outer, end.inner, start.inner, color});
        }
    }

    auto DrawOutlinedTriangle(DrawList& list, const Triangle& vertices, Outline outline) -> void
    {
        const auto& [a, b, c] = vertices;
        const double twiceArea = std::abs(((double{b.x} - a.x) * (double{c.y} - a.y)) - ((double{b.y} - a.y) * (double{c.x} - a.x)));

        if (twiceArea == 0 || !std::isfinite(twiceArea))
        {
            return;
        }

        const auto length = [](const Vertex& start, const Vertex& end) { return std::hypot(double{end.x} - start.x, double{end.y} - start.y); };

        const double oppositeA = length(b, c);
        const double oppositeB = length(c, a);
        const double oppositeC = length(a, b);
        const double perimeter = oppositeA + oppositeB + oppositeC;
        const double inradius = twiceArea / perimeter;
        const Point pa{.x = a.x, .y = a.y};
        const Point pb{.x = b.x, .y = b.y};
        const Point pc{.x = c.x, .y = c.y};

        if (outline.thickness >= inradius)
        {
            list.draw(fungl::Triangle{pa, pb, pc, outline.color});
            return;
        }

        // Scaling about the incenter moves all three edges inward by the same
        // distance. Apply the same weights to RGBA to preserve the gradient.
        const double fraction = outline.thickness / inradius;
        const auto inset = [&](const Vertex& vertex)
        {
            const auto blend = [&](float original, const std::array<float, 3>& components)
            {
                const auto& [x, y, z] = components;
                const double center = ((oppositeA * x) + (oppositeB * y) + (oppositeC * z)) / perimeter;
                return static_cast<float>(std::lerp(double{original}, center, fraction));
            };

            return Vertex{
                .x = blend(vertex.x, {a.x, b.x, c.x}),
                .y = blend(vertex.y, {a.y, b.y, c.y}),
                .color =
                    {
                        .r = blend(vertex.color.r, {a.color.r, b.color.r, c.color.r}),
                        .g = blend(vertex.color.g, {a.color.g, b.color.g, c.color.g}),
                        .b = blend(vertex.color.b, {a.color.b, b.color.b, c.color.b}),
                        .a = blend(vertex.color.a, {a.color.a, b.color.a, c.color.a}),
                    },
            };
        };

        const auto innerA = inset(a);
        const auto innerB = inset(b);
        const auto innerC = inset(c);
        list.draw(fungl::Triangle{innerA, innerB, innerC});

        const OutlinePoint cornerA{.outer = pa, .inner = {.x = innerA.x, .y = innerA.y}};
        const OutlinePoint cornerB{.outer = pb, .inner = {.x = innerB.x, .y = innerB.y}};
        const OutlinePoint cornerC{.outer = pc, .inner = {.x = innerC.x, .y = innerC.y}};
        DrawOutlineEdge(list, cornerA, cornerB, outline.color);
        DrawOutlineEdge(list, cornerB, cornerC, outline.color);
        DrawOutlineEdge(list, cornerC, cornerA, outline.color);
    }
}
