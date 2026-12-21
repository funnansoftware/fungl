#pragma once

import std;
import fungl;

struct Spark
{
    fungl::Point origin;
    fungl::Point velocity;
    fungl::Color color;
    float age;
    float lifetime;

    [[nodiscard]] auto position(float seconds) const -> fungl::Point
    {
        // Air resistance slows the burst while gravity bends the trails downward.
        constexpr float gravity = 180;
        const float travel = seconds * (1 - 0.25f * seconds);
        return {origin.x + velocity.x * travel, origin.y + velocity.y * travel + 0.5f * gravity * seconds * seconds};
    }

    auto draw(fungl::DrawList& list) const -> void
    {
        const float brightness = std::min(1.0f, (lifetime - age) * 1.6f);
        const auto head = position(age);
        auto start = head;

        // Sample the same flight path a little earlier for each dimmer segment.
        constexpr int segments = 7;

        for (int i = 1; i <= segments; ++i)
        {
            const auto end = position(std::max(0.0f, age - 0.045f * i));
            const float strength = static_cast<float>(segments + 1 - i) / segments;
            const fungl::Color tint{color.r, color.g, color.b, brightness * strength};
            list.draw(fungl::Line{.start = start, .end = end, .thickness = 3.2f * strength, .color = tint});
            start = end;
        }

        list.draw(fungl::Circle{.center = head, .radius = 7, .color = {color.r, color.g, color.b, 0.12f * brightness}});
        list.draw(fungl::Circle{.center = head, .radius = 3, .color = {color.r, color.g, color.b, 0.7f * brightness}});
        list.draw(fungl::Circle{.center = head, .radius = 1.5f, .color = {1, 1, 1, brightness}});
    }
};
