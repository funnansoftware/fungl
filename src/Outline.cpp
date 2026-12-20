module fungl;

import std;
import :outline;

namespace fungl::detail
{
    auto drawOutlineEdge(DrawList& list, Point a, Point b, Point innerA, Point innerB, Color color) -> void
    {
        list.draw(fungl::Triangle{a, b, innerB, color});

        if (innerA.x != innerB.x || innerA.y != innerB.y)
        {
            list.draw(fungl::Triangle{a, innerB, innerA, color});
        }
    }

    auto drawOutlinedTriangle(DrawList& list, const Triangle& vertices, Outline outline) -> void
    {
        const auto& [a, b, c] = vertices;
        const double twiceArea = std::abs((double{b.x} - a.x) * (double{c.y} - a.y) - (double{b.y} - a.y) * (double{c.x} - a.x));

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
        const Point pa{a.x, a.y};
        const Point pb{b.x, b.y};
        const Point pc{c.x, c.y};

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
            const auto blend = [&](float original, float x, float y, float z)
            {
                const double center = (oppositeA * x + oppositeB * y + oppositeC * z) / perimeter;
                return static_cast<float>(std::lerp(double{original}, center, fraction));
            };

            return Vertex{
                blend(vertex.x, a.x, b.x, c.x),
                blend(vertex.y, a.y, b.y, c.y),
                {
                    blend(vertex.color.r, a.color.r, b.color.r, c.color.r),
                    blend(vertex.color.g, a.color.g, b.color.g, c.color.g),
                    blend(vertex.color.b, a.color.b, b.color.b, c.color.b),
                    blend(vertex.color.a, a.color.a, b.color.a, c.color.a),
                },
            };
        };

        const auto innerA = inset(a);
        const auto innerB = inset(b);
        const auto innerC = inset(c);
        list.draw(fungl::Triangle{innerA, innerB, innerC});
        drawOutlineEdge(list, pa, pb, {innerA.x, innerA.y}, {innerB.x, innerB.y}, outline.color);
        drawOutlineEdge(list, pb, pc, {innerB.x, innerB.y}, {innerC.x, innerC.y}, outline.color);
        drawOutlineEdge(list, pc, pa, {innerC.x, innerC.y}, {innerA.x, innerA.y}, outline.color);
    }
}
