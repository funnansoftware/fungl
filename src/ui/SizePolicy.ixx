export module fungl.ui:size_policy;

import std;
import :axis_policy;

export extern "C++" namespace fungl::ui
{
    struct SizePolicy
    {
        AxisPolicy width{};
        AxisPolicy height{};

        [[nodiscard]] constexpr auto operator==(const SizePolicy&) const noexcept -> bool = default;
    };
}
