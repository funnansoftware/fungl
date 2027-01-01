export module fungl.ui:action;

import std;
import :activated;
import :toggled;
import :chosen;

export extern "C++" namespace fungl::ui
{
    using Action = std::variant<Activated, Toggled, Chosen>;
}
