#include "Platform.h"

#include <emscripten/em_js.h>
#include <span>

// These single-canvas examples have one host per Emscripten module. The
// callback only queues work for the event loop. Never reenter a suspended draw.
extern "C" EMSCRIPTEN_KEEPALIVE void RequestControl(accessibility::Request request, void* owner, unsigned id, int activate)
{
    request(owner, id, activate != 0);
}

// clang-format off
EM_JS(void, CreateControls, (void* owner, accessibility::Request request), {
    Module['controls'] = Module['createControlHost']((id, activate) =>
        Module['_RequestControl'](request, owner, id, activate));
});

EM_JS(void, DestroyControls, (), {
    Module['controls'].destroy();
    delete Module['controls'];
});

EM_JS(void, AddControl, (unsigned id, unsigned parent, unsigned role, unsigned state, const char* name,
                         float left, float top, float right, float bottom), {
    Module['controls'].nodes.push({id, parent, role, state, name: UTF8ToString(name), left, top, right, bottom});
});

EM_JS(void, PublishControls, (float width, float height), {
    Module['controls'].publish(width, height);
});

EM_JS(void, AnnounceControl, (const char* message), {
    Module['controls'].announce(UTF8ToString(message));
});

EM_JS(void, LeaveControls, (bool backward), {
    Module['controls'].leave(backward);
});
// clang-format on

namespace accessibility
{
    auto Create(void*, void* owner, Request request) -> void*
    {
        CreateControls(owner, request);
        return owner;
    }

    auto Destroy(void*) -> void
    {
        DestroyControls();
    }

    auto Publish(void*, const Node* nodes, unsigned count, float width, float height) -> void
    {
        for (const auto& node : std::span{nodes, count})
        {
            AddControl(node.id, node.parent, node.role, node.state, node.name, node.left, node.top, node.right, node.bottom);
        }

        PublishControls(width, height);
    }

    auto Announce(void*, const char* message) -> void
    {
        AnnounceControl(message);
    }

    auto Leave(void*, bool backward) -> void
    {
        LeaveControls(backward);
    }
}
