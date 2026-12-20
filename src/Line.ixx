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
        float thickness{1.0f};
        Color color{1.0f, 1.0f, 1.0f};

        auto draw(DrawList& list) const -> void
        {
            const float dx = end.x - start.x;
            const float dy = end.y - start.y;
            const float length = std::hypot(dx, dy);

            if (length == 0 || !std::isfinite(length) || thickness <= 0 || !std::isfinite(thickness))
            {
                return;
            }

            // Offset both endpoints perpendicular to the segment to keep its ends flat.
            const float halfThickness = thickness * 0.5f;
            const Point offset{dy / length * halfThickness, -dx / length * halfThickness};
            const Point startLeft{start.x + offset.x, start.y + offset.y};
            const Point endLeft{end.x + offset.x, end.y + offset.y};
            const Point endRight{end.x - offset.x, end.y - offset.y};
            const Point startRight{start.x - offset.x, start.y - offset.y};
            list.draw(Triangle{startLeft, endLeft, endRight, color});
            list.draw(Triangle{startLeft, endRight, startRight, color});
        }
    };
}
