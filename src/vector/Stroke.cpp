module fungl.vector;

import std;
import fungl;

extern "C++" namespace fungl::vector
{
    namespace
    {
        using Quad = std::array<Vertex, 4>;

        [[nodiscard]] auto InvalidStroke(std::string message) -> std::unexpected<Error>
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidStroke, .message = std::move(message)}};
        }

        [[nodiscard]] auto Finite(Point point) noexcept -> bool
        {
            return std::isfinite(point.x) && std::isfinite(point.y);
        }

        // Bound both segments at a corner by the same radius. For two unit
        // vectors pointing away from the corner, their distance is twice the
        // sine of the half angle. A miter beyond the limit becomes a bevel.
        [[nodiscard]] auto Reach(Point direction, Point neighbor, const StrokeStyle& style) noexcept -> float
        {
            const float radius = style.thickness * 0.5F;

            if (neighbor == Point{})
            {
                return style.cap == LineCap::Square ? radius * std::numbers::sqrt2_v<float> : radius;
            }

            if (style.join == LineJoin::Miter)
            {
                const float sine = Distance(direction, neighbor) * 0.5F;

                if (sine >= 1.0F / style.miterLimit)
                {
                    return radius / sine;
                }
            }

            return radius;
        }

        [[nodiscard]] auto Encode(std::span<const Point> points, std::size_t i, bool closed, const StrokeStyle& style) noexcept -> std::optional<Quad>
        {
            const auto count = std::size(points);
            const auto start = points[i];
            const auto end = points[(i + 1) % count];
            const auto delta = end - start;
            const float length = Length(delta);

            if (!std::isfinite(length) || length == 0)
            {
                return std::nullopt;
            }

            const auto tangent = Normalize(delta);
            const auto previous = i == 0 && !closed ? Point{} : Normalize(points[(i + count - 1) % count] - start);
            const auto next = i + 2 == count && !closed ? Point{} : Normalize(points[(i + 2) % count] - end);
            const float from = Reach(tangent, previous, style);
            const float to = Reach(-tangent, next, style);
            const float left = std::min(start.x - from, end.x - to);
            const float right = std::max(start.x + from, end.x + to);
            const float top = std::min(start.y - from, end.y - to);
            const float bottom = std::max(start.y + from, end.y + to);

            // Keep the exact endpoints for join ownership. The other diagonal
            // supplies the bounds and a third point off the line so the shader
            // can recover the transformed perpendicular even under shear.
            const bool descending = (delta.x > 0) == (delta.y > 0);
            Point c{.x = descending ? right : left, .y = top};
            Point d{.x = descending ? left : right, .y = bottom};

            // Prefer the corner near the start to keep a short perpendicular
            // accurate even on a long, nearly axis-aligned segment.
            if (DistanceSquared(start, c) > DistanceSquared(start, d))
            {
                std::swap(c, d);
            }

            const Point basis{.x = Dot(tangent, c - start), .y = Cross(tangent, c - start)};

            if (!Finite(c) || !Finite(d) || !Finite(basis) || basis.y == 0)
            {
                return std::nullopt;
            }

            // Analytic.slang reads neighbors in this segment's local basis.
            // A zero direction denotes a cap. A negative radius requests pixels.
            constexpr float stroke = -3.0F;
            const float radius = style.thickness * 0.5F;
            const Color neighbors{.r = Dot(tangent, previous), .g = Cross(tangent, previous), .b = Dot(tangent, next), .a = Cross(tangent, next)};
            return Quad{Vertex{.x = start.x, .y = start.y, .texCoord = {.x = stroke, .y = static_cast<float>(style.join)}},
                        Vertex{.x = end.x,
                               .y = end.y,
                               .color = neighbors,
                               .texCoord = {.x = length, .y = style.units == StrokeUnits::Pixels ? -radius : radius}},
                        Vertex{.x = c.x,
                               .y = c.y,
                               .color = {.r = basis.x, .g = basis.y},
                               .texCoord = {.x = static_cast<float>(style.cap), .y = style.miterLimit}},
                        Vertex{.x = d.x, .y = d.y}};
        }
    }

    auto Stroke::create(const Path& path, StrokeStyle style) -> std::expected<Stroke, Error>
    {
        const float radius = style.thickness * 0.5F;

        if (!std::isfinite(radius) || radius <= 0)
        {
            return InvalidStroke("Stroke thickness must have a positive finite half width");
        }

        if (!std::isfinite(style.miterLimit) || style.miterLimit < 1)
        {
            return InvalidStroke("Stroke miter limit must be finite and at least one");
        }

        const auto& [red, green, blue, alpha] = style.color;

        if (!std::isfinite(red) || !std::isfinite(green) || !std::isfinite(blue) || !std::isfinite(alpha))
        {
            return InvalidStroke("Stroke color components must be finite");
        }

        if (style.cap > LineCap::Round || style.join > LineJoin::Round || style.units > StrokeUnits::Pixels || style.edges > EdgeMode::Smooth)
        {
            return InvalidStroke("Invalid stroke cap, join, units or edge mode");
        }

        std::size_t total{};

        for (const auto& contour : path.contours_)
        {
            if (!std::ranges::all_of(contour.points, Finite))
            {
                return InvalidStroke("Stroke coordinates must be finite");
            }

            total += contour.segmentCount();
        }

        if (total == 0)
        {
            return InvalidStroke("A stroke needs at least one nonzero segment");
        }

        std::vector<Quad> quads;
        quads.reserve(total);

        for (const auto& contour : path.contours_)
        {
            const auto count = contour.segmentCount();
            const bool closed = count == std::size(contour.points);

            for (const auto i : std::views::iota(0UZ, count))
            {
                const auto quad = Encode(contour.points, i, closed, style);

                if (!quad)
                {
                    return InvalidStroke("Stroke segment or its bounds cannot be represented");
                }

                quads.push_back(*quad);
            }
        }

        return Stroke{detail::PreparedStroke{std::move(quads), style.edges}, style.color};
    }
}
