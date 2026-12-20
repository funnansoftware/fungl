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
        Color color{1.0f, 1.0f, 1.0f};
        Outline outline{};

        auto draw(DrawList& list) const -> void
        {
            list.draw(Ellipse{center, radius, radius, color, outline});
        }
    };
}
