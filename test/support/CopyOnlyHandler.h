#pragma once

import fungl;

namespace test
{
    struct CopyOnlyHandler
    {
        CopyOnlyHandler() = default;
        ~CopyOnlyHandler() = default;
        CopyOnlyHandler(const CopyOnlyHandler&) = default;
        CopyOnlyHandler(CopyOnlyHandler&&) = delete;
        auto operator=(const CopyOnlyHandler&) -> CopyOnlyHandler& = default;
        auto operator=(CopyOnlyHandler&&) -> CopyOnlyHandler& = delete;

        auto operator()(fungl::EventWindow event) const -> void;
    };
}
