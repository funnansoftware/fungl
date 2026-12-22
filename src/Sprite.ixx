export module fungl:sprite;

import std;
import :color;
import :draw_list;
import :point;
import :size;
import :texture;
import :texture_rect;

export namespace fungl
{
    struct Sprite
    {
        Texture texture;
        Point position{};
        Size size{};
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

            if (rect.x == 0 && rect.y == 0 && rect.width == 0 && rect.height == 0)
            {
                rect = {.x = 0, .y = 0, .width = width, .height = height};
            }

            if (rect.x < 0 || rect.y < 0 || rect.width <= 0 || rect.height <= 0 || rect.x > width - rect.width || rect.y > height - rect.height)
            {
                return;
            }

            const auto destination = size.width == 0 && size.height == 0 ? Size{.width = rect.width, .height = rect.height} : size;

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
            const auto angle = std::remainder(static_cast<double>(rotation), 360.0) * std::numbers::pi / 180.0;
            const auto cosine = static_cast<float>(std::cos(angle));
            const auto sine = static_cast<float>(std::sin(angle));

            for (auto& vertex : vertices)
            {
                const float x = vertex.x;
                const float y = vertex.y;
                vertex.x = position.x + (x * cosine) - (y * sine);
                vertex.y = position.y + (x * sine) + (y * cosine);
            }

            list.drawQuad(vertices, texture.resource_);
        }
    };
}
