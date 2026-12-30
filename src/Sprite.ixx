export module fungl:sprite;

import std;
import :color;
import :draw_list;
import :point;
import :size;
import :texture;
import :texture_rect;
import :transform_2d;

export namespace fungl
{
    struct Sprite
    {
        Texture texture;
        Point position{};
        Size size{};
        // Texels. A repeating texture allows a region that extends beyond it.
        TextureRect source{};
        Color color{.r = 1.0F, .g = 1.0F, .b = 1.0F};
        Point origin{};
        float rotation{}; // Clockwise degrees around origin, which is placed at position.
        bool flipX{};
        bool flipY{};

        constexpr auto draw(DrawList& list) const -> void
        {
            const auto [width, height] = texture.size();
            auto rect = source;

            if (rect == TextureRect{})
            {
                rect = {.x = 0, .y = 0, .width = width, .height = height};
            }

            if (rect.width <= 0 || rect.height <= 0)
            {
                return;
            }

            if (texture.options().wrap == TextureWrap::Repeat)
            {
                // Any region can repeat, as long as its far corner is representable.
                constexpr auto maximum = std::numeric_limits<int>::max();

                if (rect.x > maximum - rect.width || rect.y > maximum - rect.height)
                {
                    return;
                }

                // Whole tiles do not change the picture. Small coordinates keep the precision of a float.
                rect.x %= width;
                rect.y %= height;
            }
            else if (rect.x < 0 || rect.y < 0 || rect.x > width - rect.width || rect.y > height - rect.height)
            {
                return;
            }

            const auto destination = size == Size{} ? Size{.width = rect.width, .height = rect.height} : size;

            if (destination.width <= 0 || destination.height <= 0 || !std::isfinite(rotation) || !std::isfinite(origin.x) || !std::isfinite(origin.y)
                || !std::isfinite(position.x) || !std::isfinite(position.y))
            {
                return;
            }

            // Reverse the sampling direction without moving the pivot or changing winding.
            if (flipX)
            {
                rect.x += rect.width;
                rect.width = -rect.width;
            }

            if (flipY)
            {
                rect.y += rect.height;
                rect.height = -rect.height;
            }

            if (rotation == 0)
            {
                const Point topLeft{.x = position.x - origin.x, .y = position.y - origin.y};
                list.drawQuad(DrawList::makeQuad(topLeft, destination, color, rect), texture.resource_);
                return;
            }

            auto vertices = DrawList::makeQuad({.x = -origin.x, .y = -origin.y}, destination, color, rect);
            const auto turn = Transform2D::rotation(rotation);

            for (auto& vertex : vertices)
            {
                const float x = vertex.x;
                const float y = vertex.y;
                vertex.x = position.x + (x * turn.xx) + (y * turn.xy);
                vertex.y = position.y + (x * turn.yx) + (y * turn.yy);
            }

            list.drawQuad(vertices, texture.resource_);
        }
    };
}
