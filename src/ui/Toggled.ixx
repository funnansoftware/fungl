export module fungl.ui:toggled;

import std;
import :control_id;

export extern "C++" namespace fungl::ui
{
    struct Toggled
    {
        ControlId id;
        bool checked{};
    };
}
