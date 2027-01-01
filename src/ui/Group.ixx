export module fungl.ui:group;

import std;
import :layout;

export extern "C++" namespace fungl::ui
{
    struct Group
    {
        std::optional<Layout> layout = std::nullopt;
    };
}
