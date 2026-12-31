#include "Drawing.h"

namespace panel
{
    auto Line(fungl::RenderTarget& target, fungl::Point from, fungl::Point to, fungl::Color color, float width) -> void
    {
        target.draw(fungl::Line{.start = from, .end = to, .thickness = width, .color = color});
    }

    auto Box(fungl::RenderTarget& target, fungl::Point position, fungl::Size size, fungl::Color color) -> void
    {
        target.draw(fungl::Rectangle{.position = position, .size = size, .color = color});
    }

    auto Label(fungl::RenderTarget& target, fungl::Point center, std::string_view text, fungl::Color color, float height) -> void
    {
        constexpr float cell = 6;
        constexpr float rows = 7;
        const float scale = height / rows;
        const float width = ((cell * static_cast<float>(std::size(text))) - 1) * scale;
        fungl::Text label;
        label.text = text;
        label.color = color;
        const auto origin = center - fungl::Point{.x = width, .y = height} * 0.5F;
        target.draw(label, {.transform = fungl::Transform2D::translation(origin) * fungl::Transform2D::scaling(scale, scale)});
    }
}
