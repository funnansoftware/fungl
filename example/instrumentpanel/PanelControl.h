#pragma once

import std;

namespace panel
{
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

    inline constexpr std::array RangeControls{PanelControl::Range10, PanelControl::Range20, PanelControl::Range40, PanelControl::Range80};
}
