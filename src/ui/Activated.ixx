export module fungl.ui:activated;

import std;
import :control_id;

export extern "C++" namespace fungl::ui
{
    struct Activated
    {
        ControlId id;
    };
}
