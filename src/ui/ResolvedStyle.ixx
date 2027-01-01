export module fungl.ui:resolved_style;

import std;
import :padding;
import :align;

import :style;

extern "C++" namespace fungl::ui
{
    // Shared by interface partitions without exporting a public type name.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    struct ResolvedStyle
    {
        static constexpr float DefaultFontSize = 16;

        float cornerRadius{4};
        float borderWidth{1};
        float fontSize{DefaultFontSize};
        Padding padding = 0;
        Align captionAlign{Align::Center};

        [[nodiscard]] constexpr auto operator==(const ResolvedStyle&) const noexcept -> bool = default;
    };
}
