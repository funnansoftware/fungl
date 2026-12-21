#include "House.h"

namespace test
{
    auto House::draw(fungl::DrawList& list) const -> void
    {
        list.draw(walls);
        list.draw(roof);
    }
}
