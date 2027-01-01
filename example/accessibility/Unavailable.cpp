#include "Platform.h"

// Other platforms retain the standalone examples' existing keyboard behavior.
namespace accessibility
{
    auto Destroy(void*) -> void
    {
    }

    auto Publish(void*, const Node*, unsigned, float, float) -> void
    {
    }

    auto Announce(void*, const char*) -> void
    {
    }

    auto Leave(void*, bool) -> void
    {
    }
}
