export module fungl.ui:style;

import std;
import :padding;
import :align;

export extern "C++" namespace fungl::ui
{
    struct Style
    {
        std::optional<float> cornerRadius = std::nullopt;
        std::optional<float> borderWidth = std::nullopt;
        std::optional<float> fontSize = std::nullopt;
        std::optional<Padding> padding = std::nullopt;
        std::optional<Align> captionAlign = std::nullopt;

        [[nodiscard]] constexpr auto operator==(const Style&) const noexcept -> bool = default;
    };
}
