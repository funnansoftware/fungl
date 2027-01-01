export module fungl.ui:insets;

import std;

export extern "C++" namespace fungl::ui
{
    struct Insets
    {
        float left{};
        float top{};
        float right{};
        float bottom{};

        [[nodiscard]] constexpr auto operator==(const Insets&) const noexcept -> bool = default;
    };
}
