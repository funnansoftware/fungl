#pragma once

import fungl;

namespace test
{
    struct MutableDraw
    {
        auto draw(fungl::DrawList&) -> void;
    };
}
