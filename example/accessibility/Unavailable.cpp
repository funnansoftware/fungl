#include "Platform.h"

// Other platforms retain the standalone examples' existing keyboard behavior.
namespace accessibility
{
    auto Destroy(void* /*platform*/) -> void
    {
    }

    auto Publish(void* /*platform*/, const Node* /*nodes*/, unsigned /*count*/, float /*width*/, float /*height*/) -> void
    {
    }

    auto Announce(void* /*platform*/, const char* /*message*/) -> void
    {
    }

    auto Leave(void* /*platform*/, bool /*backward*/) -> void
    {
    }
}
