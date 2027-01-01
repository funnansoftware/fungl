export module fungl.ui:padding;

import std;
import :insets;

export extern "C++" namespace fungl::ui
{
    struct Padding : Insets
    {
        constexpr Padding(float all = 0) noexcept : Insets{.left = all, .top = all, .right = all, .bottom = all}
        {
        }

        constexpr Padding(Insets sides) noexcept : Insets{sides}
        {
        }
    };
}
