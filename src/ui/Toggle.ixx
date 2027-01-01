export module fungl.ui:toggle;

import std;

export extern "C++" namespace fungl::ui
{
    struct Toggle
    {
        // Allow either field to be omitted in aggregate initialization.
        // NOLINTBEGIN(readability-redundant-member-init)
        std::string text{};
        std::string name{};
        // NOLINTEND(readability-redundant-member-init)
        bool checked{};
    };
}
