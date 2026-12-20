#ifndef FUNGL_TEST_SUPPORT_NON_VOID_DRAW_H
#define FUNGL_TEST_SUPPORT_NON_VOID_DRAW_H

import fungl;

namespace test
{
    struct NonVoidDraw
    {
        auto draw(fungl::DrawList&) const -> bool;
    };
}

#endif
