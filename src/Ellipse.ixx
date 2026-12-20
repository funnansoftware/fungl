export module fungl:ellipse;

import std;
import :draw_list;
import :graphics;
import :outline;
import :point;
import :triangle;

export namespace fungl
{
    struct Ellipse
    {
        Point center{};
        float radiusX{};
        float radiusY{};
        Color color{1.0f, 1.0f, 1.0f};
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
            const int segments = 4 * detail::segmentsPerQuadrant(std::max(radiusX, radiusY));
            const double step = 2 * std::numbers::pi / segments;
            const Point first{center.x + radiusX, center.y};
            const Point firstInner = hasBorder ? inset(1, 0) : first;
            Point previous = first;
            Point previousInner = firstInner;

            for (int i = 1; i <= segments; ++i)
            {
                Point next = first;
                Point inner = firstInner;

                if (i < segments)
                {
                    const double angle = step * i;
                    const float cosine = static_cast<float>(std::cos(angle));
                    const float sine = static_cast<float>(std::sin(angle));
                    next = {center.x + radiusX * cosine, center.y + radiusY * sine};
                    inner = hasBorder ? inset(cosine, sine) : next;
                }

                if (inner.x != previousInner.x || inner.y != previousInner.y)
                {
                    list.draw(Triangle{center, previousInner, inner, fill});
                }

                if (hasBorder)
                {
                    detail::drawOutlineEdge(list, previous, next, previousInner, inner, outline.color);
                }

                previous = next;
                previousInner = inner;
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
                const double tip = std::sqrt((major * major - minor * minor) * (1 - distance * distance / (minor * minor)));

                if (radiusX > radiusY)
                {
                    return {center.x + static_cast<float>(std::copysign(tip, cosine)), center.y};
                }

                return {center.x, center.y + static_cast<float>(std::copysign(tip, sine))};
            }

            return {
                center.x + static_cast<float>(radiusX * cosine - distance * nx / length),
                center.y + static_cast<float>(radiusY * sine - distance * ny / length),
            };
        }
    };
}
