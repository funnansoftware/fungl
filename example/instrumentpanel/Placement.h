#pragma once

import std;
import fungl;

namespace panel
{
    enum class Portal : std::uint8_t
    {
        Radar,
        Flight
    };

    enum class Dock : std::uint8_t
    {
        First,
        Second,
        Free
    };

    struct Placement
    {
        static constexpr float MinimumScale = 0.6F;

        Dock dock{Dock::Free};
        // Fractions of the travel left after fitting the floating frame.
        // The first coordinate follows the dock order, even in portrait.
        fungl::Point fraction{};
        float scale{1};

        constexpr auto operator==(const Placement&) const noexcept -> bool = default;
    };

    using Placements = std::array<Placement, 2>;
    inline constexpr Placements Tiled{Placement{.dock = Dock::First}, Placement{.dock = Dock::Second}};
}
