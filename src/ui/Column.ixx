export module fungl.ui:column;

import std;
import :align;
import :padding;

export extern "C++" namespace fungl::ui
{
    struct Column
    {
        Padding padding = 0;
        float spacing{};
        Align main{Align::Start};
        std::optional<Align> cross = std::nullopt;

        [[nodiscard]] constexpr auto operator==(const Column&) const noexcept -> bool = default;
    };
}
