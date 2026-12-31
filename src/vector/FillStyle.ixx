export module fungl.vector:fill_style;

import std;
import fungl;
import :fill_rule;
import :gradient;

export extern "C++" namespace fungl::vector
{
    struct FillStyle
    {
        Color color{.r = 1.0F, .g = 1.0F, .b = 1.0F};
        FillRule rule{FillRule::NonZero};
        std::optional<EdgeMode> edges = std::nullopt;
        // The fill color tints the gradient when present.
        std::optional<Gradient> gradient = std::nullopt;
    };
}
