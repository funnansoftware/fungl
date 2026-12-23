export module fungl.scene:node_info;

import std;
import fungl;
import :node_id;

export extern "C++" namespace fungl::scene
{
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
    };
}
