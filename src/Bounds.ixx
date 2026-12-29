export module fungl:bounds;

import std;
import :point;

export namespace fungl
{
    // Axis-aligned edges in one coordinate space. Left and top belong to the box, right and bottom do not.
    struct Bounds
    {
        float left{};
        float top{};
        float right{};
        float bottom{};

        [[nodiscard]] constexpr auto empty() const noexcept -> bool
        {
            // Ordered comparisons also exclude NaN and infinities during constant evaluation.
            constexpr auto validSpan = [](float start, float end)
            {
                using Limits = std::numeric_limits<float>;
                return Limits::lowest() <= start && start < end && end <= Limits::max();
            };
            return !validSpan(left, right) || !validSpan(top, bottom);
        }

        [[nodiscard]] constexpr auto contains(Point point) const noexcept -> bool
        {
            return !empty() && left <= point.x && point.x < right && top <= point.y && point.y < bottom;
        }

        // A nonempty box can share any of the enclosing box's edges.
        [[nodiscard]] constexpr auto encloses(Bounds other) const noexcept -> bool
        {
            return !empty() && !other.empty() && left <= other.left && top <= other.top && other.right <= right && other.bottom <= bottom;
        }

        [[nodiscard]] constexpr auto intersects(Bounds other) const noexcept -> bool
        {
            return !empty() && !other.empty() && left < other.right && other.left < right && top < other.bottom && other.top < bottom;
        }

        // Touching at an edge or corner leaves no shared area.
        [[nodiscard]] constexpr auto intersection(Bounds other) const noexcept -> Bounds
        {
            if (!intersects(other))
            {
                return {};
            }

            return {.left = std::max(left, other.left),
                    .top = std::max(top, other.top),
                    .right = std::min(right, other.right),
                    .bottom = std::min(bottom, other.bottom)};
        }

        constexpr auto operator==(const Bounds&) const noexcept -> bool = default;
    };
}
