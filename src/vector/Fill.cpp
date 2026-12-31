module fungl.vector;

import std;
import fungl;

extern "C++" namespace fungl::vector
{
    namespace
    {
        using Edge = detail::PathRecords::value_type;

        [[nodiscard]] auto InvalidFill(std::string message) -> std::unexpected<Error>
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidFill, .message = std::move(message)}};
        }

        // Split at the roots of the derivative in each axis. On each resulting
        // span a horizontal ray meets the curve at most once, and the endpoints
        // bound every crossing. Keep the cubic itself for arbitrary camera zoom.
        auto Extrema(double start, double first, double second, double end, auto add) -> void
        {
            const double a = (end - start) + (3 * (first - second));
            const double b = (start - first) + (second - first);
            const double c = first - start;
            const double discriminant = (b * b) - (a * c);

            if (a == 0)
            {
                if (b != 0)
                {
                    add(-c / (2 * b));
                }
            }
            else if (discriminant > 0)
            {
                const double q = -b - std::copysign(std::sqrt(discriminant), b);
                add(q / a);
                add(c / q);
            }
        }

        auto AppendEdge(detail::PathRecords& edges, Edge edge) -> void
        {
            auto& [start, first, second, end] = edge;

            if (start == first && second == end)
            {
                edges.push_back(edge);
                return;
            }

            constexpr auto maxRoots = 4UZ;
            std::array<double, maxRoots> roots{};
            std::size_t count{};
            const auto add = [&](double t)
            {
                if (t > 0 && t < 1)
                {
                    std::span{roots}[count++] = t;
                }
            };
            Extrema(start.x, first.x, second.x, end.x, add);
            Extrema(start.y, first.y, second.y, end.y, add);
            const auto cuts = std::span{roots}.first(count);
            std::ranges::sort(cuts);
            double previous{};

            for (const double cut : cuts)
            {
                if (cut == previous)
                {
                    continue;
                }

                const auto t = static_cast<float>((cut - previous) / (1 - previous));
                const auto a = Lerp(start, first, t);
                const auto b = Lerp(first, second, t);
                const auto c = Lerp(second, end, t);
                const auto left = Lerp(a, b, t);
                const auto right = Lerp(b, c, t);
                const auto middle = Lerp(left, right, t);
                edges.push_back({start, a, left, middle});
                edge = {middle, right, c, end};
                previous = cut;
            }

            edges.push_back(edge);
        }

        // A signed area of zero is valid for a self-intersecting path. Only
        // discard a contour when all of its original points lie on one line.
        // Test before degree elevation or subdivision can introduce rounding.
        [[nodiscard]] auto Collinear(const auto& contour) -> bool
        {
            const auto origin = contour.start;
            auto other = origin;
            const auto onLine = [&](Point p)
            {
                if (other == origin)
                {
                    other = p;
                }

                const double dx = static_cast<double>(other.x) - origin.x;
                const double dy = static_cast<double>(other.y) - origin.y;
                return dx * (static_cast<double>(p.y) - origin.y) == dy * (static_cast<double>(p.x) - origin.x);
            };

            return std::ranges::all_of(
                contour.segments, [&](const auto& segment) { return onLine(segment.end) && std::ranges::all_of(segment.controlPoints(), onLine); });
        }

        [[nodiscard]] auto AppendContour(detail::PathRecords& edges, const auto& contour) -> bool
        {
            auto start = contour.start;

            if (!std::isfinite(start.x) || !std::isfinite(start.y))
            {
                return false;
            }

            const auto offset = std::size(edges);

            for (const auto& segment : contour.segments)
            {
                const auto edge = segment.cubic(start);

                if (!edge)
                {
                    return false;
                }

                AppendEdge(edges, *edge);
                start = segment.end;
            }

            if (Collinear(contour))
            {
                edges.resize(offset);
            }
            else if (start != contour.start)
            {
                edges.push_back({start, start, contour.start, contour.start});
            }

            return true;
        }

        [[nodiscard]] auto NormalizeEdges(detail::PathRecords& edges) -> Bounds
        {
            const auto points = edges | std::views::join;
            const auto [left, right] = std::ranges::minmax(points, {}, &Point::x);
            const auto [top, bottom] = std::ranges::minmax(points, {}, &Point::y);

            // Both the center and the axis vectors must fit in the vertex shader.
            const auto representable = [](float low, float high) { return low < high && std::isfinite(high - low) && std::isfinite(high + low); };

            if (!representable(left.x, right.x) || !representable(top.y, bottom.y))
            {
                return {};
            }

            const auto normalize = [](double value, double low, double high) { return static_cast<float>((2 * (value - low) / (high - low)) - 1); };

            for (auto& point : points)
            {
                point.x = normalize(point.x, left.x, right.x);
                point.y = normalize(point.y, top.y, bottom.y);
            }

            return {.left = left.x, .top = top.y, .right = right.x, .bottom = bottom.y};
        }
    }

    auto Fill::create(const Path& path, const FillStyle& style) -> std::expected<Fill, Error>
    {
        const auto& [red, green, blue, alpha] = style.color;

        if (!std::isfinite(red) || !std::isfinite(green) || !std::isfinite(blue) || !std::isfinite(alpha))
        {
            return InvalidFill("Fill color components must be finite");
        }

        if (style.rule > FillRule::EvenOdd || style.edges > EdgeMode::Smooth)
        {
            return InvalidFill("Invalid fill rule or edge mode");
        }

        detail::PathRecords edges;

        for (const auto& contour : path.contours_)
        {
            if (!AppendContour(edges, contour))
            {
                return InvalidFill("Fill coordinates must be finite");
            }
        }

        if (std::empty(edges))
        {
            return InvalidFill("A fill requires a non-collinear contour");
        }

        // The analytic vertex format carries the edge count as an exact float.
        constexpr auto maxEdges = 1UZ << std::numeric_limits<float>::digits;

        if (std::size(edges) > maxEdges)
        {
            return InvalidFill("Too many fill edges");
        }

        const auto bounds = NormalizeEdges(edges);

        if (bounds.empty())
        {
            return InvalidFill("Fill bounds cannot be represented");
        }

        const auto count = static_cast<float>(std::size(edges));

        if (style.gradient)
        {
            if (auto result = style.gradient->appendTo(edges, ErrorCode::InvalidFill); !result)
            {
                return std::unexpected{std::move(result.error())};
            }
        }

        const auto [left, top, right, bottom] = bounds;
        constexpr float fillKind = -5;
        // Preserve the original center and half extents through CPU transforms.
        const Point center{.x = std::midpoint(left, right), .y = std::midpoint(top, bottom)};
        const Point extent{.x = (right - left) / 2, .y = (bottom - top) / 2};
        const std::array quad{Vertex{.x = left, .y = top, .texCoord = {.x = fillKind, .y = static_cast<float>(style.rule)}},
                              Vertex{.x = right, .y = top, .texCoord = {.x = count, .y = style.gradient ? 1.0F : 0.0F}},
                              Vertex{.x = right, .y = bottom, .color = {.b = center.x, .a = center.y}},
                              Vertex{.x = left, .y = bottom, .texCoord = extent}};
        return Fill{detail::PreparedPath{{quad}, style.edges, std::make_shared<const detail::PathRecords>(std::move(edges))}, style.color};
    }
}
