#ifndef FUNGL_TEST_SUPPORT_MUTABLE_DRAW_H
#define FUNGL_TEST_SUPPORT_MUTABLE_DRAW_H

import fungl;

namespace test
{
    struct MutableDraw
    {
        auto draw(fungl::DrawList&) -> void;
    };
}

#endif
