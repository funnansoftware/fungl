export module fungl:rectangle;

import std;
import :draw_list;
import :graphics;
import :outline;
import :point;
import :triangle;

export namespace fungl
{
    struct Rectangle
    {
        Point position{};
        Size size{};
        Color color{1.0f, 1.0f, 1.0f};
        Outline outline{};
        float radius{};

        auto draw(DrawList& list) const -> void
        {
            if (size.width <= 0 || size.height <= 0)
            {
                return;
            }

            const float inset = outline.visible() ? outline.thickness : 0;

            if (radius > 0 && std::isfinite(radius))
            {
                return drawRounded(list, inset);
            }

            const Point topRight{position.x + static_cast<float>(size.width), position.y};
            const Point bottomLeft{position.x, position.y + static_cast<float>(size.height)};
            const Point bottomRight{topRight.x, bottomLeft.y};

            if (2 * inset >= size.width || 2 * inset >= size.height)
            {
                list.draw(Triangle{position, topRight, bottomRight, outline.color});
                list.draw(Triangle{position, bottomRight, bottomLeft, outline.color});
                return;
            }

            const Point innerTopLeft{position.x + inset, position.y + inset};
            const Point innerTopRight{topRight.x - inset, innerTopLeft.y};
            const Point innerBottomLeft{innerTopLeft.x, bottomLeft.y - inset};
            const Point innerBottomRight{innerTopRight.x, innerBottomLeft.y};
            list.draw(Triangle{innerTopLeft, innerTopRight, innerBottomRight, color});
            list.draw(Triangle{innerTopLeft, innerBottomRight, innerBottomLeft, color});

            if (inset > 0)
            {
                detail::drawOutlineEdge(list, position, topRight, innerTopLeft, innerTopRight, outline.color);
                detail::drawOutlineEdge(list, topRight, bottomRight, innerTopRight, innerBottomRight, outline.color);
                detail::drawOutlineEdge(list, bottomRight, bottomLeft, innerBottomRight, innerBottomLeft, outline.color);
                detail::drawOutlineEdge(list, bottomLeft, position, innerBottomLeft, innerTopLeft, outline.color);
            }
        }

    private:
        auto drawRounded(DrawList& list, float thickness) const -> void
        {
            const float halfWidth = static_cast<float>(size.width) * 0.5f;
            const float halfHeight = static_cast<float>(size.height) * 0.5f;
            const Point center{position.x + halfWidth, position.y + halfHeight};
            const float limit = std::min(halfWidth, halfHeight);
            const float clampedRadius = std::min(radius, limit);
            const int segments = detail::segmentsPerQuadrant(clampedRadius);
            const bool covered = thickness >= limit;
            const Color fill = covered ? outline.color : color;
            const float inset = covered ? 0 : thickness;

            // Both arcs share a center until the inset reaches the radius.
            // A thicker outline leaves a square inner corner.
            const auto point = [&](Point corner, Point normal, float offset)
            {
                const float margin = std::max(clampedRadius, offset);
                const float arcRadius = margin - offset;
                return Point{
                    center.x + corner.x * (halfWidth - margin) + normal.x * arcRadius,
                    center.y + corner.y * (halfHeight - margin) + normal.y * arcRadius,
                };
            };

            // Walk clockwise from the top-left tangent. The first sample of
            // each arc connects to the previous one with a straight edge.
            constexpr std::array normals{Point{0, -1}, Point{1, 0}, Point{0, 1}, Point{-1, 0}};
            Point previous = point({-1, -1}, normals[0], 0);
            Point previousInner = point({-1, -1}, normals[0], inset);

            for (std::size_t i = 0; i < std::size(normals); ++i)
            {
                const Point from = normals[i];
                const Point to = normals[(i + 1) % std::size(normals)];
                const Point corner{from.x + to.x, from.y + to.y};

                for (int j = 0; j <= segments; ++j)
                {
                    const double angle = std::numbers::pi * 0.5 * j / segments;
                    const float cosine = j == segments ? 0 : static_cast<float>(std::cos(angle));
                    const float sine = static_cast<float>(std::sin(angle));
                    const Point normal{from.x * cosine + to.x * sine, from.y * cosine + to.y * sine};
                    const Point outer = point(corner, normal, 0);
                    const Point inner = inset > 0 ? point(corner, normal, inset) : outer;

                    if (inner.x != previousInner.x || inner.y != previousInner.y)
                    {
                        list.draw(Triangle{center, previousInner, inner, fill});
                    }

                    if (inset > 0 && (outer.x != previous.x || outer.y != previous.y))
                    {
                        detail::drawOutlineEdge(list, previous, outer, previousInner, inner, outline.color);
                    }

                    previous = outer;
                    previousInner = inner;
                }
            }
        }
    };
}
