#ifndef FUNGL_TEST_SUPPORT_TRIANGLE_WITH_BASE_H
#define FUNGL_TEST_SUPPORT_TRIANGLE_WITH_BASE_H

import fungl;

namespace test
{
    struct TriangleWithBase
    {
        fungl::Triangle triangle;
        fungl::Rectangle base;

        auto draw(fungl::DrawList& list) const -> void
        {
            list.draw(triangle);
            list.draw(base);
        }
    };
}

#endif
