export module fungl.vector:stroke_style;

import std;
import fungl;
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
    };
}
