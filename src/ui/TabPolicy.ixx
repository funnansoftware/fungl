export module fungl.ui:tab_policy;

import std;

export extern "C++" namespace fungl::ui
{
    enum class TabPolicy : std::uint8_t
    {
        Wrap,
        Leave
    };
}
