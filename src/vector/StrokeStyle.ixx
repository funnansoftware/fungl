export module fungl.vector:stroke_style;

import std;
import fungl;
import :dash_pattern;
import :gradient;
import :line_join;

export extern "C++" namespace fungl::vector
{
    struct StrokeStyle
    {
        static constexpr float DefaultMiterLimit = 4.0F;

        float thickness{1.0F};
        Color color{.r = 1.0F, .g = 1.0F, .b = 1.0F};
        LineCap cap{LineCap::Flat};
        LineJoin join{LineJoin::Miter};
        // Maximum distance from a corner to the tip in half widths. Longer miters become bevels.
        float miterLimit{DefaultMiterLimit};
        StrokeUnits units{StrokeUnits::Local};
        std::optional<EdgeMode> edges = std::nullopt;
        // Alternating dash and gap lengths along the path in local units.
        // Empty is solid. A positive offset starts farther into the pattern.
        // GCC warns about omitted aggregate members without an explicit default.
        // NOLINTNEXTLINE(readability-redundant-member-init)
        DashPattern dashes{};
        float dashOffset{};
        // The stroke color tints one gradient across all dashes and contours.
        std::optional<Gradient> gradient = std::nullopt;
    };
}
