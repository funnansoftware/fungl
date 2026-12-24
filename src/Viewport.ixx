export module fungl:viewport;

import :point;
import :size;

export namespace fungl
{
    // Position and extent in the parent viewport's logical coordinates.
    struct Viewport
    {
        Point position{};
        Size size{};

        constexpr auto operator==(const Viewport&) const noexcept -> bool = default;
    };
}
