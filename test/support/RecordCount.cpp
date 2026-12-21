#include "RecordCount.h"

namespace test
{
    auto RecordCount::draw(fungl::DrawList& list) const -> void
    {
        counts.get().push_back(std::size(list.triangles()));
    }
}
