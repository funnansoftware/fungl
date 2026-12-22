export module fungl:circle;

import :draw_list;
import :ellipse;
import :graphics;
import :outline;
import :point;

export namespace fungl
{
    struct Circle
    {
        Point center{};
        float radius{};
        Color color{.r = 1.0F, .g = 1.0F, .b = 1.0F};
        Outline outline{};

        constexpr auto draw(DrawList& list) const -> void
        {
            list.draw(Ellipse{.center = center, .radiusX = radius, .radiusY = radius, .color = color, .outline = outline});
        }
    };
}
