export module fungl.scene:transform_edit;

import fungl;
import :node_id;

export extern "C++" namespace fungl::scene
{
    struct TransformEdit
    {
        NodeId id;
        Transform2D local;
    };
}
