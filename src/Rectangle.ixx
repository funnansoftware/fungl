export module fungl:rectangle;

import std;
import :bounds;
import :draw_list;
import :graphics;
import :outline;
import :outline_point;
import :point;
import :triangle;

export namespace fungl
{
    struct Rectangle
    {
        Point position{};
        Size size{};
        Color color{.r = 1.0F, .g = 1.0F, .b = 1.0F};
        Outline outline{};
        float radius{};

        // The outer box in drawing coordinates, including the corners of a rounded rectangle.
        [[nodiscard]] constexpr auto bounds() const noexcept -> Bounds
        {
            return {.left = position.x,
                    .top = position.y,
                    .right = position.x + static_cast<float>(size.width),
                    .bottom = position.y + static_cast<float>(size.height)};
        }

        auto draw(DrawList& list) const -> void
        {
            if (size.width <= 0 || size.height <= 0)
            {
                return;
            }

            const float inset = outline.visible() ? outline.thickness : 0;

            if (rounded())
            {
                drawRounded(list, inset);
                return;
            }

            const auto box = bounds();
            const Point topRight{.x = box.right, .y = box.top};
            const Point bottomLeft{.x = box.left, .y = box.bottom};
            const Point bottomRight{.x = box.right, .y = box.bottom};

            if (2 * inset >= static_cast<float>(size.width) || 2 * inset >= static_cast<float>(size.height))
            {
                list.draw(Triangle{position, topRight, bottomRight, outline.color});
                list.draw(Triangle{position, bottomRight, bottomLeft, outline.color});
                return;
            }

            const auto [innerTopLeft, innerTopRight, innerBottomRight, innerBottomLeft] = corners(inset);
            list.draw(Triangle{innerTopLeft, innerTopRight, innerBottomRight, color});
            list.draw(Triangle{innerTopLeft, innerBottomRight, innerBottomLeft, color});

            if (inset > 0)
            {
                const detail::OutlinePoint topLeftCorner{.outer = position, .inner = innerTopLeft};
                const detail::OutlinePoint topRightCorner{.outer = topRight, .inner = innerTopRight};
                const detail::OutlinePoint bottomRightCorner{.outer = bottomRight, .inner = innerBottomRight};
                const detail::OutlinePoint bottomLeftCorner{.outer = bottomLeft, .inner = innerBottomLeft};
                detail::DrawOutlineEdge(list, topLeftCorner, topRightCorner, outline.color);
                detail::DrawOutlineEdge(list, topRightCorner, bottomRightCorner, outline.color);
                detail::DrawOutlineEdge(list, bottomRightCorner, bottomLeftCorner, outline.color);
                detail::DrawOutlineEdge(list, bottomLeftCorner, topLeftCorner, outline.color);
            }
        }

    private:
        friend class RenderList;
        friend class RenderTarget;

        [[nodiscard]] constexpr auto rounded() const noexcept -> bool
        {
            return radius > 0 && std::isfinite(radius);
        }

        [[nodiscard]] constexpr auto corners(float inset) const noexcept -> std::array<Point, 4>
        {
            const auto box = bounds();
            const Point first{.x = box.left + inset, .y = box.top + inset};
            const Point last{.x = box.right - inset, .y = box.bottom - inset};
            return {first, Point{.x = last.x, .y = first.y}, last, Point{.x = first.x, .y = last.y}};
        }

        auto drawRounded(DrawList& list, float thickness) const -> void
        {
            const float halfWidth = static_cast<float>(size.width) * 0.5F;
            const float halfHeight = static_cast<float>(size.height) * 0.5F;
            const Point center{.x = position.x + halfWidth, .y = position.y + halfHeight};
            const float limit = std::min(halfWidth, halfHeight);
            const float clampedRadius = std::min(radius, limit);
            const int segments = detail::SegmentsPerQuadrant(clampedRadius);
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
                    .x = center.x + (corner.x * (halfWidth - margin)) + (normal.x * arcRadius),
                    .y = center.y + (corner.y * (halfHeight - margin)) + (normal.y * arcRadius),
                };
            };

            // Walk clockwise from the top-left tangent. The first sample of
            // each arc connects to the previous one with a straight edge.
            constexpr std::array normals{Point{.x = 0, .y = -1}, Point{.x = 1, .y = 0}, Point{.x = 0, .y = 1}, Point{.x = -1, .y = 0}};
            detail::OutlinePoint previous{
                .outer = point({.x = -1, .y = -1}, normals.front(), 0),
                .inner = point({.x = -1, .y = -1}, normals.front(), inset),
            };

            for (const auto& from : normals)
            {
                // The next normal is a quarter turn clockwise.
                const Point to{.x = 0 - from.y, .y = from.x};
                const Point corner{.x = from.x + to.x, .y = from.y + to.y};

                for (int j = 0; j <= segments; ++j)
                {
                    const double angle = std::numbers::pi * 0.5 * j / segments;
                    const float cosine = j == segments ? 0 : static_cast<float>(std::cos(angle));
                    const auto sine = static_cast<float>(std::sin(angle));
                    const Point normal{.x = (from.x * cosine) + (to.x * sine), .y = (from.y * cosine) + (to.y * sine)};
                    const Point outer = point(corner, normal, 0);
                    const detail::OutlinePoint current{.outer = outer, .inner = inset > 0 ? point(corner, normal, inset) : outer};

                    if (current.inner != previous.inner)
                    {
                        list.draw(Triangle{center, previous.inner, current.inner, fill});
                    }

                    if (inset > 0 && outer != previous.outer)
                    {
                        detail::DrawOutlineEdge(list, previous, current, outline.color);
                    }

                    previous = current;
                }
            }
        }
    };
}
