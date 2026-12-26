#pragma once

import fungl;

namespace test
{
    struct House
    {
        fungl::Rectangle walls;
        fungl::Triangle roof;

        auto draw(fungl::DrawList& list) const -> void;
    };
}
