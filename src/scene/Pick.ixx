export module fungl.scene:pick;

import fungl;
import :node_id;

export extern "C++" namespace fungl::scene
{
    struct Pick
    {
        NodeId id;
        // In the captured drawable's coordinates, before node placement.
        Point local;
    };
}
