#pragma once

namespace accessibility
{
    // Plain values keep C++ module imports out of the platform adapters.
    // Zero is the root. Each name is borrowed only for the duration of Publish.
    struct Node
    {
        unsigned id, parent, role, state;
        const char* name;
        float left, top, right, bottom;
    };

    using Request = void (*)(void*, unsigned, bool);

    [[nodiscard]] auto Create(void* window, void* owner, Request request) -> void*;
    auto Destroy(void* platform) -> void;
    auto Publish(void* platform, const Node* nodes, unsigned count, float width, float height) -> void;
    auto Announce(void* platform, const char* message) -> void;
    auto Leave(void* platform, bool backward) -> void;
}
