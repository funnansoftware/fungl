#pragma once

#include "PanelLayout.h"

namespace panel
{
    // Keep the original placement until release so cancellation never has to
    // reconstruct a slot or invert a constrained move.
    struct PortalDrag
    {
        enum class Kind : std::uint8_t
        {
            Move,
            Resize
        };

        Kind kind{Kind::Move};
        Portal portal{Portal::Radar};
        fungl::Point start;
        std::optional<Placements> preview;

        auto update(const PanelLayout& initial, fungl::Point pointer) -> void;
    };
}
