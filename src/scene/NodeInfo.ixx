export module fungl.scene:node_info;

import std;
import fungl;
import :node_id;

export extern "C++" namespace fungl::scene
{
    enum class RenderOrder : std::uint8_t
    {
        Painter,
        Optimized
    };

    struct NodeInfo
    {
        std::optional<NodeId> parent;
        std::optional<NodeId> firstChild;
        std::optional<NodeId> nextSibling;
        bool isGroup{};
        Transform2D localTransform;
        Transform2D worldTransform;
        bool visible{true};
        bool effectivelyVisible{true};
        std::optional<Viewport> viewport{};
        std::optional<Camera> camera{};
        std::optional<ShaderBinding> shader{};
        RenderOrder renderOrder{RenderOrder::Painter};
    };
}
