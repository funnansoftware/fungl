#pragma once

import std;
import fungl;

// Drawing and hit testing use the same rectangles, measured in whole window units.
struct Layout
{
    static constexpr int side = 16;

    explicit Layout(fungl::Size size)
        : unit{std::max(1, std::min(size.width / 115, size.height / 80))}, left{(size.width - 109 * unit) / 2}, top{(size.height - 74 * unit) / 2}
    {
    }

    int unit;
    int left;
    int top;

    [[nodiscard]] auto position(int x, int y) const -> fungl::Point
    {
        return {static_cast<float>(left + x * unit), static_cast<float>(top + y * unit)};
    }

    [[nodiscard]] auto box(int x, int y, int width, int height) const -> fungl::Rectangle
    {
        return {.position = position(x, y), .size = {width * unit, height * unit}};
    }

    [[nodiscard]] auto tile(int x, int y) const -> fungl::Rectangle
    {
        return box(4 * x, 10 + 4 * y, 4, 4);
    }

    fungl::Rectangle canvas = box(0, 10, 4 * side, 4 * side);
    fungl::Rectangle preview = box(68, 14, 41, 24);
    fungl::Rectangle pencil = box(68, 68, 20, 6);
    fungl::Rectangle eraser = box(89, 68, 20, 6);
    fungl::Rectangle undo = box(62, 0, 11, 6);
    fungl::Rectangle clear = box(75, 0, 11, 6);
    fungl::Rectangle save = box(88, 0, 21, 6);

    [[nodiscard]] auto swatch(int index) const -> fungl::Rectangle
    {
        return box(68 + 7 * (index % 6), 45 + 7 * (index / 6), 6, 6);
    }

    [[nodiscard]] static auto contains(const fungl::Rectangle& area, fungl::Point point) -> bool
    {
        const float x = point.x - area.position.x;
        const float y = point.y - area.position.y;
        return x >= 0 && y >= 0 && x < area.size.width && y < area.size.height;
    }

    [[nodiscard]] auto cell(fungl::Point point) const -> std::optional<int>
    {
        if (!contains(canvas, point))
        {
            return std::nullopt;
        }

        const int x = static_cast<int>(point.x - canvas.position.x) / (4 * unit);
        const int y = static_cast<int>(point.y - canvas.position.y) / (4 * unit);
        return y * side + x;
    }
};
