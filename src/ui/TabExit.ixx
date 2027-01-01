export module fungl.ui:tab_exit;

import std;

export extern "C++" namespace fungl::ui
{
    enum class TabExit : std::uint8_t
    {
        None,
        Forward,
        Backward
    };
}
