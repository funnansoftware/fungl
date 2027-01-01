export module fungl:ellipse;

import std;
import :draw_list;
import :edge_mode;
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
        std::optional<EdgeMode> edges = std::nullopt;

        auto draw(DrawList& list) const -> void
        {
            if (!valid())
            {
                return;
            }

            const float thickness = outline.visible() ? outline.thickness : 0;
            const bool covered = thickness >= std::min(radiusX, radiusY);
            const bool hasBorder = thickness > 0 && !covered;
            const Color fill = covered ? outline.color : color;
            const auto mode = edges ? edges : list.edges_;
            const float borderWidth = hasBorder ? thickness : 0;

            if (mode == EdgeMode::Smooth)
            {
                list.drawAnalytic(analyticQuad(fill, borderWidth), {.edges = mode});
                return;
            }

            const auto first = std::size(list.triangles_);
            drawContour(segmentCount(), hasBorder ? &list : nullptr, Fill{.list = &list, .center = center, .color = fill});

            if (!mode && first < std::size(list.triangles_))
            {
                auto quad = analyticQuad(fill, borderWidth);

                // Smooth replay uses the alternate quad instead of the projected contour.
                if (list.active_ != nullptr)
                {
                    for (auto& vertex : quad)
                    {
                        const auto position = list.active_->apply({.x = vertex.x, .y = vertex.y});
                        vertex.x = position.x;
                        vertex.y = position.y;
                    }
                }

                list.curves_.push_back({.first = first, .end = std::size(list.triangles_), .quad = quad});
            }
        }

    private:
        friend class RenderList;
        friend class RenderTarget;

        [[nodiscard]] auto analyticQuad(Color fill, float borderWidth) const noexcept -> std::array<Vertex, 4>
        {
            auto vertices = DrawList::curveQuad(center, {.x = radiusX, .y = radiusY}, fill);
            // Analytic.slang reads the second color as the inward outline.
            vertices[0].texCoord = {.x = -1, .y = borderWidth};
            vertices[1].texCoord = {.x = radiusX, .y = radiusY};
            vertices[1].color = outline.color;
            return vertices;
        }

        [[nodiscard]] auto valid() const noexcept -> bool
        {
            const bool validX = radiusX > 0 && std::isfinite(std::abs(center.x) + radiusX);
            const bool validY = radiusY > 0 && std::isfinite(std::abs(center.y) + radiusY);
            return validX && validY;
        }

        [[nodiscard]] auto segmentCount() const noexcept -> int
        {
            return valid() ? 4 * detail::SegmentsPerQuadrant(std::max(radiusX, radiusY)) : 0;
        }

        // A named type keeps the sampler's return type consistent across module imports.
        struct DirectionSampler
        {
            double step;

            [[nodiscard]] auto operator()(int index) const noexcept -> Point
            {
                const double angle = step * index;
                return {.x = static_cast<float>(std::cos(angle)), .y = static_cast<float>(std::sin(angle))};
            }
        };

        [[nodiscard]] static auto directionSampler(int segments) noexcept -> DirectionSampler
        {
            return {.step = 2 * std::numbers::pi / segments};
        }

        // GCC 16 cannot import Ellipse when this contour specialization uses a local lambda type.
        struct Fill
        {
            DrawList* list{};
            Point center;
            Color color;

            auto operator()(Point from, Point to) const -> void
            {
                list->draw(Triangle{center, from, to, color});
            }
        };

        auto drawContour(int segments, DrawList* border, const Fill& emit) const -> void
        {
            const auto direction = directionSampler(segments);

            if (border != nullptr)
            {
                drawContour<true>(segments, border, direction, emit);
            }
            else
            {
                drawContour<false>(segments, nullptr, direction, emit);
            }
        }

        template <bool HasBorder>
        auto drawContour(int segments, DrawList* border, const auto& direction, const auto& emit) const -> void
        {
            // Keep the same outer contour with or without an outline.
            const Point start{.x = center.x + radiusX, .y = center.y};
            const detail::OutlinePoint first{.outer = start, .inner = HasBorder ? inset(1, 0) : start};
            auto previous = first;

            for (int i = 1; i <= segments; ++i)
            {
                auto next = first;

                if (i < segments)
                {
                    const auto [cosine, sine] = direction(i);
                    next.outer = {.x = center.x + (radiusX * cosine), .y = center.y + (radiusY * sine)};
                    next.inner = HasBorder ? inset(cosine, sine) : next.outer;
                }

                if (next.inner != previous.inner)
                {
                    emit(previous.inner, next.inner);
                }

                if constexpr (HasBorder)
                {
                    detail::DrawOutlineEdge(*border, previous, next, outline.color);
                }

                previous = next;
            }
        }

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
