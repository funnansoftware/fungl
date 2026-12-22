export module fungl:line;

import std;
import :draw_list;
import :graphics;
import :point;
import :triangle;

export namespace fungl
{
    struct Line
    {
        Point start{};
        Point end{};
        float thickness{1.0F};
        Color color{.r = 1.0F, .g = 1.0F, .b = 1.0F};

        constexpr auto draw(DrawList& list) const -> void
        {
            const float dx = end.x - start.x;
            const float dy = end.y - start.y;
            const float length = std::hypot(dx, dy);

            if (length == 0 || !std::isfinite(length) || thickness <= 0 || !std::isfinite(thickness))
            {
                return;
            }

            // Offset both endpoints perpendicular to the segment to keep its ends flat.
            const float halfThickness = thickness * 0.5F;
            const Point offset{.x = dy / length * halfThickness, .y = -dx / length * halfThickness};
            const Point startLeft{.x = start.x + offset.x, .y = start.y + offset.y};
            const Point endLeft{.x = end.x + offset.x, .y = end.y + offset.y};
            const Point endRight{.x = end.x - offset.x, .y = end.y - offset.y};
            const Point startRight{.x = start.x - offset.x, .y = start.y - offset.y};
            list.draw(Triangle{startLeft, endLeft, endRight, color});
            list.draw(Triangle{startLeft, endRight, startRight, color});
        }
    };
}
