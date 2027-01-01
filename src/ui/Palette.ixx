export module fungl.ui:palette;

import std;
import fungl;

export extern "C++" namespace fungl::ui
{
    struct Palette
    {
        std::optional<Color> surface = std::nullopt;
        std::optional<Color> background = std::nullopt;
        std::optional<Color> foreground = std::nullopt;
        std::optional<Color> accent = std::nullopt;
        std::optional<Color> accentForeground = std::nullopt;
        std::optional<Color> border = std::nullopt;
        std::optional<Color> hovered = std::nullopt;
        std::optional<Color> pressed = std::nullopt;
        std::optional<Color> disabled = std::nullopt;
        std::optional<Color> disabledBackground = std::nullopt;
        std::optional<Color> focus = std::nullopt;

        [[nodiscard]] constexpr auto operator==(const Palette&) const noexcept -> bool = default;
    };
}
