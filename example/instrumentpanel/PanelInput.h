#pragma once

import std;
import fungl.ui;

#include "PortalDrag.h"

namespace panel
{
    // The initiating pointer owns a portal drag or manual steering gesture
    // until release. Dropping the gesture restores the controls' routing.
    struct PanelInput
    {
        using Finger = std::pair<std::uint64_t, std::uint64_t>;
        using Pointer = std::variant<std::uint32_t, Finger>;

        Pointer owner;
        fungl::ui::InputSuspension suspension;
        std::optional<PortalDrag> drag;
    };
}
