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
            // A gap cuts the join with the preceding span, even if the
            // path loops back to the same point before the next dash.
            bool breakBefore{};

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

        [[nodiscard]] auto Split(const Span& span, auto interpolate) noexcept -> std::pair<Span, Span>
        {
            const auto a = interpolate(span.start, span.first);
            const auto b = interpolate(span.first, span.second);
            const auto c = interpolate(span.second, span.end);
            const auto left = interpolate(a, b);
            const auto right = interpolate(b, c);
            const auto center = interpolate(left, right);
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
                    const auto [left, right] =
                        Split(span, [](Point a, Point b) { return Point{.x = std::midpoint(a.x, b.x), .y = std::midpoint(a.y, b.y)}; });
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

            for (const auto& segment : contour.segments)
            {
                const auto cubic = segment.cubic(start);

                if (!cubic)
                {
                    return false;
                }

                const auto& [origin, first, second, end] = *cubic;
                const Span span{.start = origin, .first = first, .second = second, .end = end};

                if (std::holds_alternative<std::monostate>(segment.controls))
                {
                    spans.push_back(span);
                }
                else
                {
                    Subdivide(span, spans);
                }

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

        [[nodiscard]] auto Speed(const Span& span, double t) noexcept -> double
        {
            const auto derivative = [t](double start, double first, double second, double end)
            {
                const auto a = std::lerp(first - start, second - first, t);
                const auto b = std::lerp(second - first, end - second, t);
                return 3 * std::lerp(a, b, t);
            };
            const double dx = derivative(span.start.x, span.first.x, span.second.x, span.end.x);
            const double dy = derivative(span.start.y, span.first.y, span.second.y, span.end.y);
            return std::sqrt((dx * dx) + (dy * dy));
        }

        // Five-point Gauss-Legendre integration on a regular cubic span. Measure
        // the arc itself so changing the number of spans doesn't move the dashes.
        [[nodiscard]] auto ArcLength(const Span& span, double t = 1) noexcept -> double
        {
            if (span.straight())
            {
                return t * std::hypot(static_cast<double>(span.end.x) - span.start.x, static_cast<double>(span.end.y) - span.start.y);
            }

            constexpr double inner = 0.5384693101056831;
            constexpr double outer = 0.9061798459386640;
            constexpr double middleWeight = 0.5688888888888889;
            constexpr double innerWeight = 0.4786286704993665;
            constexpr double outerWeight = 0.2369268850561891;
            const double mid = t / 2;
            const auto pair = [&](double node) { return Speed(span, mid * (1 - node)) + Speed(span, mid * (1 + node)); };
            return mid * ((middleWeight * Speed(span, mid)) + (innerWeight * pair(inner)) + (outerWeight * pair(outer)));
        }

        [[nodiscard]] auto Parameter(const Span& span, double distance, double length) noexcept -> double
        {
            double t = distance / length;

            if (span.straight() || distance == 0 || distance == length)
            {
                return t;
            }

            // At a stationary endpoint distance grows quadratically. Start
            // Newton's method with the inverse of that speed profile.
            if (span.start == span.first)
            {
                t = std::sqrt(t);
            }
            else if (span.end == span.second)
            {
                t = 1 - std::sqrt(1 - t);
            }

            constexpr int iterations = 4;

            for (int i = 0; i < iterations; ++i)
            {
                const double speed = Speed(span, t);

                if (speed == 0)
                {
                    break;
                }

                t = std::clamp(t + ((distance - ArcLength(span, t)) / speed), 0.0, 1.0);
            }

            return t;
        }

        // Cut from the original span each time. Repeated cuts of a shrinking
        // remainder would accumulate rounding error over long paths.
        [[nodiscard]] auto Slice(const Span& span, double from, double to) noexcept -> Span
        {
            const auto at = [](double t)
            {
                return [t](Point a, Point b)
                { return Point{.x = static_cast<float>(std::lerp(a.x, b.x, t)), .y = static_cast<float>(std::lerp(a.y, b.y, t))}; };
            };

            if (span.straight())
            {
                return LineSpan(at(from)(span.start, span.end), at(to)(span.start, span.end));
            }

            const auto prefix = to == 1 ? span : Split(span, at(to)).first;
            return from == 0 ? prefix : Split(prefix, at(from / to)).second;
        }

        struct DashCursor
        {
            std::span<const float> lengths;
            double period{};
            double remaining{};
            std::size_t index{};
            bool painted{true};

            [[nodiscard]] auto consume(double available) noexcept -> double
            {
                if (remaining > available)
                {
                    remaining -= available;
                    return available;
                }

                const double step = remaining;
                index = (index + 1) % std::size(lengths);
                remaining = lengths[index];
                painted = !painted;
                return step;
            }
        };

        [[nodiscard]] auto StartDashes(const StrokeStyle& style) noexcept -> DashCursor
        {
            const auto lengths = style.dashes.lengths();
            DashCursor cursor{.lengths = lengths};

            if (std::empty(lengths))
            {
                return cursor;
            }

            // An odd list swaps paint and gap on its second pass.
            const double sum = std::accumulate(std::begin(lengths), std::end(lengths), 0.0);
            cursor.period = std::size(lengths) % 2 == 0 ? sum : 2 * sum;
            cursor.remaining = lengths.front();
            double offset = std::fmod(style.dashOffset, cursor.period);

            while (offset > 0)
            {
                offset -= cursor.consume(offset);
            }

            // Walk backwards for a negative offset. Adding the period can
            // lose a small offset entirely when the last gap is very long.
            while (offset < 0)
            {
                cursor.index = cursor.index == 0 ? std::size(lengths) - 1 : cursor.index - 1;
                cursor.remaining = -offset;
                cursor.painted = !cursor.painted;
                offset += lengths[cursor.index];
            }

            return cursor;
        }

        [[nodiscard]] auto DashContour(std::span<const Span> spans, bool closed, DashCursor cursor, std::size_t& budget, std::vector<Span>& pieces)
            -> bool
        {
            bool gap{};
            pieces.clear();

            for (const auto& span : spans)
            {
                const double length = ArcLength(span);

                if (!std::isfinite(length) || length <= 0 || length / cursor.period > static_cast<double>(budget))
                {
                    return false;
                }

                double position{};

                while (position < length)
                {
                    const bool painted = cursor.painted;
                    const double start = position;
                    const double available = length - position;
                    const double step = cursor.consume(available);
                    position = step == available ? length : std::min(start + step, length);

                    if (position <= start || budget == 0)
                    {
                        return false;
                    }

                    --budget;

                    if (!painted)
                    {
                        gap = true;
                        continue;
                    }

                    auto piece = Slice(span, Parameter(span, start, length), Parameter(span, position, length));

                    // A dash that rounds to a point cannot bridge a gap.
                    if (piece.start != piece.end)
                    {
                        piece.breakBefore = gap;
                        pieces.push_back(piece);
                        gap = false;
                    }
                }
            }

            // Only join across the seam if the path has ink on both sides.
            if (!std::empty(pieces) && (!closed || gap))
            {
                pieces.front().breakBefore = true;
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

        [[nodiscard]] auto Encode(std::span<const Span> spans, std::size_t i, const StrokeStyle& style) noexcept -> std::optional<Quad>
        {
            const auto count = std::size(spans);
            const auto& span = spans[i];
            const auto& [start, first, second, end, breakBefore] = span;
            const auto delta = end - start;
            const float length = Length(delta);

            if (!std::isfinite(length) || length == 0)
            {
                return std::nullopt;
            }

            const auto tangent = Normalize(delta);
            const auto& following = spans[(i + 1) % count];
            const auto previous = breakBefore ? Point{} : spans[(i + count - 1) % count].fromEnd();
            const auto next = following.breakBefore ? Point{} : following.fromStart();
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
            // Keep the local origin and tangent for gradient sampling after
            // transforms, even when the stroke width is in physical pixels.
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
                               .color = {.r = basis.x, .g = basis.y, .b = start.x, .a = start.y},
                               .texCoord = {.x = static_cast<float>(style.cap), .y = style.miterLimit}},
                        Vertex{.x = d.x, .y = d.y, .color = handles, .texCoord = tangent}};
        }

        [[nodiscard]] auto Validate(const StrokeStyle& style) -> std::expected<void, Error>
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

            if (!std::isfinite(style.dashOffset)
                || !std::ranges::all_of(style.dashes.lengths(), [](float length) { return length > 0 && std::isfinite(length); }))
            {
                return InvalidStroke("Dash lengths must be positive and finite and the offset must be finite");
            }

            return {};
        }
    }

    auto Stroke::create(const Path& path, const StrokeStyle& style) -> std::expected<Stroke, Error>
    {
        if (auto valid = Validate(style); !valid)
        {
            return std::unexpected{std::move(valid.error())};
        }

        std::shared_ptr<const detail::PathRecords> paint;

        if (style.gradient)
        {
            detail::PathRecords records;

            if (auto result = style.gradient->appendTo(records, ErrorCode::InvalidStroke); !result)
            {
                return std::unexpected{std::move(result.error())};
            }

            paint = std::make_shared<const detail::PathRecords>(std::move(records));
        }

        // Bound expansion across the whole path, including tiny or collapsed intervals.
        constexpr auto maxIntervals = 1'048'576UZ;
        auto budget = maxIntervals;
        const auto pattern = StartDashes(style);
        bool hasSegments{};
        std::vector<Quad> quads;
        std::vector<Span> spans;
        std::vector<Span> pieces;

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

            hasSegments = true;
            const bool closed = contour.closed && Close(spans);
            spans.front().breakBefore = !closed;

            if (!std::empty(pattern.lengths))
            {
                if (!DashContour(spans, closed, pattern, budget, pieces))
                {
                    return InvalidStroke("Dash pattern produces too many pieces or cannot be represented");
                }

                spans.swap(pieces);
            }

            if (std::empty(quads))
            {
                quads.reserve(std::size(spans));
            }

            for (const auto i : std::views::iota(0UZ, std::size(spans)))
            {
                const auto quad = Encode(spans, i, style);

                if (!quad)
                {
                    return InvalidStroke("Stroke segment or its bounds cannot be represented");
                }

                quads.push_back(*quad);
            }
        }

        if (!hasSegments)
        {
            return InvalidStroke("A stroke needs at least one nonzero segment");
        }

        return Stroke{detail::PreparedPath{std::move(quads), style.edges, std::move(paint)}, style.color};
    }
}
