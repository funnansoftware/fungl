module fungl.vector;

import std;
import fungl;

extern "C++" namespace fungl::vector
{
    Gradient::Gradient(Point origin, std::variant<Point, float> extent, std::span<const GradientStop> stops)
        : origin_{origin}, extent_{extent}, stops_{std::begin(stops), std::end(stops)}
    {
    }

    auto Gradient::linear(Point start, Point end, std::span<const GradientStop> stops) -> Gradient
    {
        return {start, end, stops};
    }

    auto Gradient::linear(Point start, Point end, std::initializer_list<GradientStop> stops) -> Gradient
    {
        return linear(start, end, std::span{stops});
    }

    auto Gradient::radial(Point center, float radius, std::span<const GradientStop> stops) -> Gradient
    {
        return {center, radius, stops};
    }

    auto Gradient::radial(Point center, float radius, std::initializer_list<GradientStop> stops) -> Gradient
    {
        return radial(center, radius, std::span{stops});
    }

    auto Gradient::appendTo(detail::PathRecords & records, ErrorCode code) const -> std::expected<void, Error>
    {
        const auto invalid = [code](std::string message) { return std::unexpected{Error{.code = code, .message = std::move(message)}}; };
        // The shader reads the stop count as an exact float.
        constexpr auto maxStops = 1UZ << std::numeric_limits<float>::digits;

        if (std::size(stops_) < 2 || std::size(stops_) > maxStops)
        {
            return invalid("A gradient needs at least two stops and a representable stop count");
        }

        float previous = 0;

        for (const auto& [offset, color] : stops_)
        {
            if (!std::isfinite(offset) || offset < previous || offset > 1)
            {
                return invalid("Gradient offsets must be finite and nondecreasing in [0, 1]");
            }

            const auto& [red, green, blue, alpha] = color;

            if (!std::isfinite(red) || !std::isfinite(green) || !std::isfinite(blue) || !std::isfinite(alpha))
            {
                return invalid("Gradient color components must be finite");
            }

            previous = offset;
        }

        if (!std::isfinite(origin_.x) || !std::isfinite(origin_.y))
        {
            return invalid("Gradient origin must be finite");
        }

        // Store a unit direction for a linear gradient. A zero direction
        // selects distance from the center for a radial gradient.
        Point direction{};
        float extent{};

        if (const auto* end = std::get_if<Point>(&extent_))
        {
            const auto axis = *end - origin_;
            extent = std::hypot(axis.x, axis.y);

            if (!std::isnormal(extent))
            {
                return invalid("Linear gradient needs a nonzero finite axis of representable length");
            }

            direction = axis / extent;
        }
        else
        {
            extent = std::get<float>(extent_);

            if (!std::isnormal(extent) || extent <= 0)
            {
                return invalid("Radial gradient needs a positive finite representable radius");
            }
        }

        // Each record occupies the same eight floats as one cubic edge.
        // Premultiply before interpolation so transparent stops don't bleed.
        records.reserve(std::size(records) + 1 + std::size(stops_));
        records.push_back({origin_, direction, Point{.x = extent, .y = static_cast<float>(std::size(stops_))}, {}});

        for (const auto& [offset, color] : stops_)
        {
            const auto [r, g, b, a] = color;
            records.push_back({Point{.x = offset}, {}, Point{.x = r * a, .y = g * a}, Point{.x = b * a, .y = a}});
        }

        return {};
    }
}
