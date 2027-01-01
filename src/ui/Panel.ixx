export module fungl.ui:panel;

import std;
import :layout;

export extern "C++" namespace fungl::ui
{
    struct Panel
    {
        std::optional<Layout> layout = std::nullopt;
        bool solid{true};
    };
}
