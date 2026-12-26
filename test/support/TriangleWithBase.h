#pragma once

import fungl;

namespace test
{
    struct TriangleWithBase
    {
        fungl::Triangle triangle;
        fungl::Rectangle base;

        auto draw(fungl::DrawList& list) const -> void;
    };
}
