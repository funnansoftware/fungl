export module fungl:ellipse;

import std;
import :draw_list;
import :graphics;
import :outline;
import :outline_point;
import :point;
import :triangle;

export namespace fungl
{
    struct Ellipse
    {
        Point center{};
        float radiusX{};
        float radiusY{};
        Color color{.r = 1.0F, .g = 1.0F, .b = 1.0F};
        Outline outline{};

        auto draw(DrawList& list) const -> void
        {
            const bool validX = radiusX > 0 && std::isfinite(std::abs(center.x) + radiusX);
            const bool validY = radiusY > 0 && std::isfinite(std::abs(center.y) + radiusY);

            if (!validX || !validY)
            {
                return;
            }

            const float thickness = outline.visible() ? outline.thickness : 0;
            const bool covered = thickness >= std::min(radiusX, radiusY);
            const bool hasBorder = thickness > 0 && !covered;
            const Color fill = covered ? outline.color : color;

            // Keep the same outer contour with or without an outline.
            const int segments = 4 * detail::SegmentsPerQuadrant(std::max(radiusX, radiusY));
            const double step = 2 * std::numbers::pi / segments;
            const Point start{.x = center.x + radiusX, .y = center.y};
            const detail::OutlinePoint first{.outer = start, .inner = hasBorder ? inset(1, 0) : start};
            auto previous = first;

            for (int i = 1; i <= segments; ++i)
            {
                auto next = first;

                if (i < segments)
                {
                    const double angle = step * i;
                    const auto cosine = static_cast<float>(std::cos(angle));
                    const auto sine = static_cast<float>(std::sin(angle));
                    next.outer = {.x = center.x + (radiusX * cosine), .y = center.y + (radiusY * sine)};
                    next.inner = hasBorder ? inset(cosine, sine) : next.outer;
                }

                if (next.inner.x != previous.inner.x || next.inner.y != previous.inner.y)
                {
                    list.draw(Triangle{center, previous.inner, next.inner, fill});
                }

                if (hasBorder)
                {
                    detail::DrawOutlineEdge(list, previous, next, outline.color);
                }

                previous = next;
            }
        }

    private:
        [[nodiscard]] auto inset(double cosine, double sine) const noexcept -> Point
        {
            // Offset along the unit normal to keep the width constant between axes.
            const double nx = radiusY * cosine;
            const double ny = radiusX * sine;
            const double length = std::hypot(nx, ny);
            const double major = std::max(radiusX, radiusY);
            const double minor = std::min(radiusX, radiusY);
            const double distance = outline.thickness;

            // Past the radius of curvature the inset would fold back on itself.
            // Join both sides at their intersection on the major axis instead.
            if (distance * major >= minor * length)
            {
                const double tip = std::sqrt(((major * major) - (minor * minor)) * (1 - (distance * distance / (minor * minor))));

                if (radiusX > radiusY)
                {
                    return {.x = center.x + static_cast<float>(std::copysign(tip, cosine)), .y = center.y};
                }

                return {.x = center.x, .y = center.y + static_cast<float>(std::copysign(tip, sine))};
            }

            return {
                .x = center.x + static_cast<float>((radiusX * cosine) - (distance * nx / length)),
                .y = center.y + static_cast<float>((radiusY * sine) - (distance * ny / length)),
            };
        }
    };
}
