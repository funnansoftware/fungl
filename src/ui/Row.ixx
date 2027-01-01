export module fungl.ui:row;

import std;
import :align;
import :padding;

export extern "C++" namespace fungl::ui
{
    struct Row
    {
        Padding padding = 0;
        float spacing{};
        Align main{Align::Start};
        std::optional<Align> cross = std::nullopt;

        [[nodiscard]] constexpr auto operator==(const Row&) const noexcept -> bool = default;
    };
}
