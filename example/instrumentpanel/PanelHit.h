#pragma once

#include "Placement.h"

namespace panel
{
    struct PanelHit
    {
        enum class Part : std::uint8_t
        {
            None,
            Tile,
            Pause,
            Reset,
            Range,
            Automatic,
            Frame
        };

        Part part{};
        Portal portal{};
        fungl::Point local{};
        std::size_t rangeIndex{};
    };
}
