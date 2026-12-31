export module fungl:circle_mask;

import std;
import :point;

export namespace fungl
{
    // Center and radius in the viewport's own logical coordinates, before the camera.
    struct CircleMask
    {
        Point center{};
        float radius{};

        [[nodiscard]] constexpr auto finite() const noexcept -> bool
        {
            return std::isfinite(center.x) && std::isfinite(center.y) && std::isfinite(radius);
        }

        constexpr auto operator==(const CircleMask&) const noexcept -> bool = default;
    };
}
