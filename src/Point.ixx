export module fungl:point;

import std;

export namespace fungl
{
    // A position or a vector. Window coordinates are measured from the top left.
    struct Point
    {
        float x{};
        float y{};

        constexpr auto operator==(const Point&) const noexcept -> bool = default;

        constexpr auto operator+=(Point other) noexcept -> Point&
        {
            x += other.x;
            y += other.y;
            return *this;
        }

        constexpr auto operator-=(Point other) noexcept -> Point&
        {
            x -= other.x;
            y -= other.y;
            return *this;
        }

        constexpr auto operator*=(float scale) noexcept -> Point&
        {
            x *= scale;
            y *= scale;
            return *this;
        }

        constexpr auto operator/=(float divisor) noexcept -> Point&
        {
            x /= divisor;
            y /= divisor;
            return *this;
        }
    };

    [[nodiscard]] constexpr auto operator+(Point left, Point right) noexcept -> Point
    {
        return left += right;
    }

    [[nodiscard]] constexpr auto operator-(Point left, Point right) noexcept -> Point
    {
        return left -= right;
    }

    [[nodiscard]] constexpr auto operator-(Point value) noexcept -> Point
    {
        return {.x = -value.x, .y = -value.y};
    }

    [[nodiscard]] constexpr auto operator*(Point value, float scale) noexcept -> Point
    {
        return value *= scale;
    }

    [[nodiscard]] constexpr auto operator*(float scale, Point value) noexcept -> Point
    {
        return value * scale;
    }

    [[nodiscard]] constexpr auto operator/(Point value, float divisor) noexcept -> Point
    {
        return value /= divisor;
    }

    [[nodiscard]] constexpr auto Dot(Point a, Point b) noexcept -> float
    {
        return (a.x * b.x) + (a.y * b.y);
    }

    // Positive for a clockwise turn in window coordinates, where y increases downwards.
    [[nodiscard]] constexpr auto Cross(Point a, Point b) noexcept -> float
    {
        return (a.x * b.y) - (a.y * b.x);
    }

    [[nodiscard]] constexpr auto LengthSquared(Point value) noexcept -> float
    {
        return Dot(value, value);
    }

    [[nodiscard]] constexpr auto DistanceSquared(Point a, Point b) noexcept -> float
    {
        return LengthSquared(b - a);
    }

    [[nodiscard]] constexpr auto Lerp(Point a, Point b, float t) noexcept -> Point
    {
        return {.x = std::lerp(a.x, b.x, t), .y = std::lerp(a.y, b.y, t)};
    }

    [[nodiscard]] auto Length(Point value) noexcept -> float;
    [[nodiscard]] auto Distance(Point a, Point b) noexcept -> float;
    // The zero vector stays zero.
    [[nodiscard]] auto Normalize(Point value) noexcept -> Point;
    // Preserve shorter vectors. A nonpositive limit returns zero.
    [[nodiscard]] auto ClampLength(Point value, float limit) noexcept -> Point;
}
