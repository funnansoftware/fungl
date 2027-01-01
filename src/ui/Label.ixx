export module fungl.ui:label;

import std;

export extern "C++" namespace fungl::ui
{
    struct Label
    {
        // Allow either field to be omitted in aggregate initialization.
        // NOLINTBEGIN(readability-redundant-member-init)
        std::string text{};
        std::string name{};
        // NOLINTEND(readability-redundant-member-init)
    };
}
