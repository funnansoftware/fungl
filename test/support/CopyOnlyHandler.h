#ifndef FUNGL_TEST_SUPPORT_COPY_ONLY_HANDLER_H
#define FUNGL_TEST_SUPPORT_COPY_ONLY_HANDLER_H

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

        // Consuming the close request leaves the window open.
        auto operator()([[maybe_unused]] fungl::EventWindow event) const -> void
        {
        }
    };
}

#endif
