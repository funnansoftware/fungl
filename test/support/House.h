#ifndef FUNGL_TEST_SUPPORT_HOUSE_H
#define FUNGL_TEST_SUPPORT_HOUSE_H

import fungl;

namespace test
{
    struct House
    {
        fungl::Rectangle walls;
        fungl::Triangle roof;

        auto draw(fungl::DrawList& list) const -> void
        {
            list.draw(walls);
            list.draw(roof);
        }
    };
}

#endif
