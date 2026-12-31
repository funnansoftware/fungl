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

        // The two handles coincide with the endpoints for a straight segment.
        struct Span
        {
            Point start;
            Point first;
            Point second;
            Point end;

            [[nodiscard]] auto straight() const noexcept -> bool
            {
                return first == start && second == end;
            }

            [[nodiscard]] auto fromStart() const noexcept -> Point
            {
                return Normalize((first == start ? second : first) - start);
            }

            [[nodiscard]] auto fromEnd() const noexcept -> Point
            {
                return Normalize((second == end ? first : second) - end);
            }
        };

        [[nodiscard]] auto LineSpan(Point start, Point end) noexcept -> Span
        {
            return {.start = start, .first = start, .second = end, .end = end};
        }

        // A cubic's derivative is a quadratic with these three control vectors.
        // Keep the turning angle small so the ends of a span stay separated
        // under stretch and the shader can start its search on the chord.
        [[nodiscard]] auto Regular(const Span& span) noexcept -> bool
        {
            const auto chord = span.end - span.start;
            constexpr float relativeLimit = 0.15F;
            const float limit = Length(chord) * relativeLimit;
            constexpr float degree = 3;
            const auto close = [&](Point edge) { return Length(edge * degree - chord) <= limit; };

            if (limit <= 0 || !std::isfinite(limit) || !close(span.second - span.first))
            {
                return false;
            }

            // When one end is stationary the chord parameter varies as t²
            // (or its reflection). The middle edge bounds the remaining two
            // derivative coefficients after factoring out the vanishing term.
            return span.first == span.start || span.second == span.end || (close(span.first - span.start) && close(span.end - span.second));
        }

        [[nodiscard]] auto Split(const Span& span) noexcept -> std::pair<Span, Span>
        {
            const auto middle = [](Point a, Point b) { return Point{.x = std::midpoint(a.x, b.x), .y = std::midpoint(a.y, b.y)}; };
            const auto a = middle(span.start, span.first);
            const auto b = middle(span.first, span.second);
            const auto c = middle(span.second, span.end);
            const auto left = middle(a, b);
            const auto right = middle(b, c);
            const auto center = middle(left, right);
            return {{.start = span.start, .first = a, .second = left, .end = center},
                    {.start = center, .first = right, .second = c, .end = span.end}};
        }

        // De Casteljau subdivision preserves the curve. Only the tiny interval
        // containing a stationary point may still have no usable tangent at
        // the depth limit. Use its chord and discard collapsed intervals.
        auto Subdivide(Span curve, std::vector<Span>& spans) -> void
        {
            constexpr auto maxDepth = 14UZ;

            struct Pending
            {
                Span span;
                std::size_t depth;
            };

            std::array<Pending, maxDepth + 1> stack{};
            stack.front() = {.span = curve, .depth = 0};
            auto count = 1UZ;

            while (count > 0)
            {
                const auto [span, depth] = stack[--count];

                if (span.straight() || depth == maxDepth)
                {
                    if (span.start != span.end)
                    {
                        spans.push_back(LineSpan(span.start, span.end));
                    }
                }
                else if (Regular(span))
                {
                    spans.push_back(span);
                }
                else
                {
                    const auto [left, right] = Split(span);
                    stack[count++] = {.span = right, .depth = depth + 1};
                    stack[count++] = {.span = left, .depth = depth + 1};
                }
            }
        }

        [[nodiscard]] auto Prepare(const auto& contour, std::vector<Span>& spans) -> bool
        {
            auto start = contour.start;

            if (!Finite(start))
            {
                return false;
            }

            spans.reserve(std::size(contour.segments) + 1);

            for (const auto& [end, controls] : contour.segments)
            {
                if (!Finite(end))
                {
                    return false;
                }

                auto span = LineSpan(start, end);

                if (const auto* control = std::get_if<Point>(&controls))
                {
                    if (!Finite(*control))
                    {
                        return false;
                    }

                    // An endpoint control traces the line at varying speed.
                    // Otherwise elevate to a cubic with the same point at every t.
                    if (*control != start && *control != end)
                    {
                        constexpr float weight = 2.0F / 3.0F;
                        span.first = Lerp(start, *control, weight);
                        span.second = Lerp(end, *control, weight);
                    }
                }
                else if (const auto* pair = std::get_if<std::array<Point, 2>>(&controls))
                {
                    if (!Finite(pair->front()) || !Finite(pair->back()))
                    {
                        return false;
                    }

                    span.first = pair->front();
                    span.second = pair->back();
                }
                else
                {
                    spans.push_back(span);
                    start = end;
                    continue;
                }

                Subdivide(span, spans);
                start = end;
            }

            return true;
        }

        [[nodiscard]] auto Close(std::vector<Span>& spans) -> bool
        {
            const auto origin = spans.front().start;
            const auto last = spans.back().end;

            // Closing a two-point polyline should not paint the line twice.
            if (std::size(spans) == 2 && origin == last && spans.front().straight() && spans.back().straight())
            {
                spans.pop_back();
            }

            if (std::size(spans) == 1 && spans.front().straight())
            {
                return false;
            }

            if (origin != last)
            {
                spans.push_back(LineSpan(last, origin));
            }

            return true;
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

        [[nodiscard]] auto Encode(std::span<const Span> spans, std::size_t i, bool closed, const StrokeStyle& style) noexcept -> std::optional<Quad>
        {
            const auto count = std::size(spans);
            const auto& span = spans[i];
            const auto& [start, first, second, end] = span;
            const auto delta = end - start;
            const float length = Length(delta);

            if (!std::isfinite(length) || length == 0)
            {
                return std::nullopt;
            }

            const auto tangent = Normalize(delta);
            const auto previous = i == 0 && !closed ? Point{} : spans[(i + count - 1) % count].fromEnd();
            const auto next = i + 1 == count && !closed ? Point{} : spans[(i + 1) % count].fromStart();
            const float from = Reach(span.straight() ? tangent : span.fromStart(), previous, style);
            const float to = Reach(span.straight() ? -tangent : span.fromEnd(), next, style);
            const float radius = style.thickness * 0.5F;
            const float left = std::min({start.x - from, end.x - to, std::min(first.x, second.x) - radius});
            const float right = std::max({start.x + from, end.x + to, std::max(first.x, second.x) + radius});
            const float top = std::min({start.y - from, end.y - to, std::min(first.y, second.y) - radius});
            const float bottom = std::max({start.y + from, end.y + to, std::max(first.y, second.y) + radius});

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
            constexpr float bezier = -4.0F;
            const Color neighbors{.r = Dot(tangent, previous), .g = Cross(tangent, previous), .b = Dot(tangent, next), .a = Cross(tangent, next)};
            const Color handles{.r = Dot(tangent, first - start),
                                .g = Cross(tangent, first - start),
                                .b = Dot(tangent, second - end),
                                .a = Cross(tangent, second - end)};
            return Quad{Vertex{.x = start.x, .y = start.y, .texCoord = {.x = span.straight() ? stroke : bezier, .y = static_cast<float>(style.join)}},
                        Vertex{.x = end.x,
                               .y = end.y,
                               .color = neighbors,
                               .texCoord = {.x = length, .y = style.units == StrokeUnits::Pixels ? -radius : radius}},
                        Vertex{.x = c.x,
                               .y = c.y,
                               .color = {.r = basis.x, .g = basis.y},
                               .texCoord = {.x = static_cast<float>(style.cap), .y = style.miterLimit}},
                        Vertex{.x = d.x, .y = d.y, .color = handles}};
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

        std::vector<Quad> quads;
        std::vector<Span> spans;

        for (const auto& contour : path.contours_)
        {
            spans.clear();

            if (!Prepare(contour, spans))
            {
                return InvalidStroke("Stroke coordinates must be finite");
            }

            if (std::empty(spans))
            {
                continue;
            }

            const bool closed = contour.closed && Close(spans);

            if (std::empty(quads))
            {
                quads.reserve(std::size(spans));
            }

            for (const auto i : std::views::iota(0UZ, std::size(spans)))
            {
                const auto quad = Encode(spans, i, closed, style);

                if (!quad)
                {
                    return InvalidStroke("Stroke segment or its bounds cannot be represented");
                }

                quads.push_back(*quad);
            }
        }

        if (std::empty(quads))
        {
            return InvalidStroke("A stroke needs at least one nonzero segment");
        }

        return Stroke{detail::PreparedStroke{std::move(quads), style.edges}, style.color};
    }
}
