export module fungl.ui:control_hit;

import std;
import fungl;
import :target;

export extern "C++" namespace fungl::ui
{
    struct ControlHit
    {
        Target target;
        Point local;
        bool enabled{};
    };
}
