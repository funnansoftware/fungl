export module fungl:rectangle;

import :draw_list;
import :graphics;
import :point;
import :triangle;

export namespace fungl
{
    struct Rectangle
    {
        Point position{};
        Size size{};
        Color color{1.0f, 1.0f, 1.0f};

        auto draw(DrawList& list) const -> void
        {
            if (size.width <= 0 || size.height <= 0)
            {
                return;
            }

            const Point topRight{position.x + static_cast<float>(size.width), position.y};
            const Point bottomLeft{position.x, position.y + static_cast<float>(size.height)};
            const Point bottomRight{topRight.x, bottomLeft.y};
            list.draw(Triangle{position, topRight, bottomRight, color});
            list.draw(Triangle{position, bottomRight, bottomLeft, color});
        }
    };
}
