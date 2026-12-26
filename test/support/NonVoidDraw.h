#pragma once

import fungl;

namespace test
{
    struct NonVoidDraw
    {
        auto draw(fungl::DrawList&) const -> bool;
    };
}
