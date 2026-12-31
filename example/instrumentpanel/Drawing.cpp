#include "Drawing.h"

namespace panel
{
    auto Line(fungl::DrawList& target, fungl::Point from, fungl::Point to, fungl::Color color, float width) -> void
    {
        target.draw(fungl::Line{.start = from, .end = to, .thickness = width, .color = color});
    }

    auto Box(fungl::DrawList& target, fungl::Point position, fungl::Size size, fungl::Color color) -> void
    {
        target.draw(fungl::Rectangle{.position = position, .size = size, .color = color});
    }

    auto LabelTransform(fungl::Point center, std::string_view text, float height) -> fungl::Transform2D
    {
        constexpr float cell = 6;
        constexpr float rows = 7;
        const float scale = height / rows;
        const float width = ((cell * static_cast<float>(std::size(text))) - 1) * scale;
        const auto origin = center - fungl::Point{.x = width, .y = height} * 0.5F;
        return fungl::Transform2D::translation(origin) * fungl::Transform2D::scaling(scale, scale);
    }

    // Integer bitmap scales fit inside a composite leaf. Fractional labels
    // use LabelTransform on their own scene node.
    auto Label(fungl::DrawList& target, fungl::Point center, std::string_view text, fungl::Color color, float height) -> void
    {
        const auto transform = LabelTransform(center, text, height);
        fungl::Text label;
        label.text = text;
        label.color = color;
        label.position = {.x = transform.tx, .y = transform.ty};
        label.scale = static_cast<int>(transform.xx);
        target.draw(label);
    }
}
