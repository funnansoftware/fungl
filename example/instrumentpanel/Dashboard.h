#pragma once

#include "Radar.h"

namespace panel
{
    auto DrawDashboard(fungl::RenderTarget& target, fungl::Size size, float density, const InstrumentPanel& instruments, Radar& radar) -> void;
}
