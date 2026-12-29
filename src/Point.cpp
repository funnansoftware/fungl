module fungl;

import std;
import :point;

namespace fungl
{
    namespace
    {
        // The length of two finite floats can exceed the float range even when the result fits.
        [[nodiscard]] auto Magnitude(Point value) noexcept -> double
        {
            return std::hypot(double{value.x}, double{value.y});
        }

        [[nodiscard]] auto Scale(Point value, double factor) noexcept -> Point
        {
            return {.x = static_cast<float>(value.x * factor), .y = static_cast<float>(value.y * factor)};
        }
    }

    auto Length(Point value) noexcept -> float
    {
        return std::hypot(value.x, value.y);
    }

    auto Distance(Point a, Point b) noexcept -> float
    {
        return Length(b - a);
    }

    auto Normalize(Point value) noexcept -> Point
    {
        const double magnitude = Magnitude(value);
        return magnitude == 0 ? Point{} : Scale(value, 1.0 / magnitude);
    }

    auto ClampLength(Point value, float limit) noexcept -> Point
    {
        if (limit <= 0)
        {
            return {};
        }

        const double magnitude = Magnitude(value);
        return magnitude > limit ? Scale(value, limit / magnitude) : value;
    }
}
