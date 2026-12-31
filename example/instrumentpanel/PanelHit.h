#pragma once

#include "PanelControl.h"
#include "Placement.h"

namespace panel
{
    struct PanelHit
    {
        PanelControl control{PanelControl::None};
        std::optional<Portal> frame;
        fungl::Point local{};
    };
}
