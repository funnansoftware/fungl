#include "TriangleWithBase.h"

namespace test
{
    auto TriangleWithBase::draw(fungl::DrawList& list) const -> void
    {
        list.draw(triangle);
        list.draw(base);
    }
}
