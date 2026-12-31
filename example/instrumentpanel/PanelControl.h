#pragma once

import std;

namespace panel
{
    // Logical tab order is independent of where a portal is docked and
    // which group the scene paints last.
    enum class PanelControl : std::uint8_t
    {
        Tile,
        Pause,
        Reset,
        Range10,
        Range20,
        Range40,
        Range80,
        Automatic,
        None
    };

    inline constexpr auto ControlCount = std::to_underlying(PanelControl::None);
    inline constexpr std::array RangeControls{PanelControl::Range10, PanelControl::Range20, PanelControl::Range40, PanelControl::Range80};

    enum class FocusMove : std::uint8_t
    {
        Next,
        Previous,
        Validate
    };
}
