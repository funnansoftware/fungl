#include "Spark.h"

import std;

auto Spark::position(float seconds) const -> fungl::Point
{
    // Air resistance slows the burst while gravity bends the trails downward.
    constexpr float gravity = 180;
    constexpr float drag = 0.25F;
    const float travel = seconds * (1 - (drag * seconds));
    const float fall = gravity * seconds * seconds / 2;
    return {.x = origin.x + (velocity.x * travel), .y = origin.y + (velocity.y * travel) + fall};
}

auto Spark::draw(fungl::DrawList& list) const -> void
{
    constexpr float fadeRate = 1.6F;
    const float brightness = std::min(1.0F, (lifetime - age) * fadeRate);
    const auto head = position(age);
    auto start = head;

    // Sample the same flight path a little earlier for each dimmer segment.
    constexpr int segments = 7;
    constexpr float interval = 0.045F;
    constexpr float width = 3.2F;
    auto tint = color;

    for (int i = 1; i <= segments; ++i)
    {
        const auto end = position(std::max(0.0F, age - (interval * static_cast<float>(i))));
        const float strength = static_cast<float>(segments + 1 - i) / segments;
        tint.a = brightness * strength;
        list.draw(fungl::Line{.start = start, .end = end, .thickness = width * strength, .color = tint});
        start = end;
    }

    constexpr float haloOpacity = 0.12F;
    constexpr float coreOpacity = 0.7F;
    constexpr float haloRadius = 7;
    constexpr float highlightRadius = 1.5F;
    tint.a = haloOpacity * brightness;
    list.draw(fungl::Circle{.center = head, .radius = haloRadius, .color = tint});
    tint.a = coreOpacity * brightness;
    list.draw(fungl::Circle{.center = head, .radius = 3, .color = tint});
    list.draw(fungl::Circle{.center = head, .radius = highlightRadius, .color = {.r = 1, .g = 1, .b = 1, .a = brightness}});
}
