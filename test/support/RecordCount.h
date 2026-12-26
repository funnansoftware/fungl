#pragma once

import std;
import fungl;

namespace test
{
    struct RecordCount
    {
        std::reference_wrapper<std::vector<std::size_t>> counts;

        auto draw(fungl::DrawList& list) const -> void;
    };
}
