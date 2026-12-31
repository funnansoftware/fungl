#pragma once

import std;
import fungl;

namespace panel
{
    inline constexpr fungl::Color Night{.r = 0.023F, .g = 0.047F, .b = 0.078F};
    inline constexpr fungl::Color Panel{.r = 0.054F, .g = 0.105F, .b = 0.156F};
    inline constexpr fungl::Color Rule{.r = 0.16F, .g = 0.265F, .b = 0.34F};
    inline constexpr fungl::Color Muted{.r = 0.55F, .g = 0.68F, .b = 0.75F};
    inline constexpr fungl::Color White{.r = 0.93F, .g = 0.98F, .b = 1};
    inline constexpr fungl::Color Amber{.r = 1, .g = 0.765F, .b = 0.28F};
    inline constexpr fungl::Color Mint{.r = 0.31F, .g = 1, .b = 0.72F};
    inline constexpr fungl::Color Cyan{.r = 0.3F, .g = 0.86F, .b = 1};

    // Scene::add and update capture the drawing synchronously.
    template <typename Paint>
    struct Artwork
    {
        Paint paint;

        auto draw(fungl::DrawList& list) const -> void
        {
            paint(list);
        }
    };

    auto Line(fungl::DrawList& target, fungl::Point from, fungl::Point to, fungl::Color color, float width = 1) -> void;
    auto Box(fungl::DrawList& target, fungl::Point position, fungl::Size size, fungl::Color color) -> void;
    inline constexpr float LabelHeight = 14;
    [[nodiscard]] auto LabelTransform(fungl::Point center, std::string_view text, float height) -> fungl::Transform2D;
    auto Label(fungl::DrawList& target, fungl::Point center, std::string_view text, fungl::Color color, float height = LabelHeight) -> void;
}
