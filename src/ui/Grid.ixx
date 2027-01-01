export module fungl.ui:grid;

import std;
import :padding;

export extern "C++" namespace fungl::ui
{
    struct Grid
    {
        std::size_t columns{1};
        Padding padding = 0;
        float spacing{};

        [[nodiscard]] constexpr auto operator==(const Grid&) const noexcept -> bool = default;
    };
}
