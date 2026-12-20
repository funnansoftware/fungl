#ifndef FUNGL_TEST_SUPPORT_RECORD_COUNT_H
#define FUNGL_TEST_SUPPORT_RECORD_COUNT_H

import std;
import fungl;

namespace test
{
    struct RecordCount
    {
        std::reference_wrapper<std::vector<std::size_t>> counts;

        auto draw(fungl::DrawList& list) const -> void
        {
            counts.get().push_back(std::size(list.triangles()));
        }
    };
}

#endif
