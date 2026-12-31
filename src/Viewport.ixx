export module fungl:viewport;

import std;
export import :circle_mask;
import :point;
import :size;

export namespace fungl
{
    // Position and extent in the parent viewport's logical coordinates.
    struct Viewport
    {
        Point position{};
        Size size{};
        std::optional<CircleMask> mask = std::nullopt;

        constexpr auto operator==(const Viewport&) const noexcept -> bool = default;
    };
}
