#include "CopyOnlyHandler.h"

namespace test
{
    auto CopyOnlyHandler::operator()([[maybe_unused]] fungl::EventWindow event) const -> void
    {
        // Consuming the close request leaves the window open.
    }
}
