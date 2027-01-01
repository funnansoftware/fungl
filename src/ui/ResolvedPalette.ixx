export module fungl.ui:resolved_palette;

import std;
import fungl;

import :palette;

extern "C++" namespace fungl::ui
{
    // Shared by interface partitions without exporting a public type name.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    struct ResolvedPalette
    {
        // Default theme colors in linear RGBA.
        // NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
        Color surface{.r = 0.08F, .g = 0.10F, .b = 0.15F};
        Color background{.r = 0.15F, .g = 0.19F, .b = 0.27F};
        Color foreground{.r = 0.96F, .g = 0.98F, .b = 1};
        Color accent{.r = 0.35F, .g = 0.85F, .b = 0.95F};
        Color accentForeground{.r = 0.04F, .g = 0.06F, .b = 0.10F};
        Color border{.r = 0.35F, .g = 0.39F, .b = 0.45F};
        Color hovered{.r = 0.96F, .g = 0.98F, .b = 1, .a = 0.12F};
        Color pressed{.r = 0.04F, .g = 0.06F, .b = 0.10F, .a = 0.40F};
        Color disabled{.r = 0.62F, .g = 0.66F, .b = 0.73F};
        Color disabledBackground{.r = 0.15F, .g = 0.19F, .b = 0.27F};
        Color focus{.r = 1, .g = 1, .b = 1};
        // NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

        [[nodiscard]] constexpr auto operator==(const ResolvedPalette&) const noexcept -> bool = default;
    };
}
