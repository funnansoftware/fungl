#pragma once

import std;
import fungl;

#include "../common/PixelLabel.h"
#include "Painter.h"

inline auto draw(fungl::Window& window, const Layout& layout, const Painter& painter) -> void
{
    constexpr fungl::Color background{0.085f, 0.086f, 0.15f};
    constexpr fungl::Color panel{0.17f, 0.17f, 0.26f};
    constexpr fungl::Color white{0.96f, 0.95f, 1};
    constexpr fungl::Color muted{0.63f, 0.64f, 0.78f};
    constexpr fungl::Color mint{0.35f, 0.95f, 0.76f};
    constexpr fungl::Color coral{1, 0.4f, 0.48f};
    const int unit = layout.unit;
    const int scale = std::max(1, (unit + 2) / 4);
    const bool compact = unit < 3;
    const auto fill = [&](fungl::Rectangle area, fungl::Color color)
    {
        area.color = color;
        window.draw(area);
    };
    const auto button = [&](fungl::Rectangle area, std::string_view text, fungl::Color color, fungl::Color ink)
    {
        area.radius = static_cast<float>(unit);
        fill(area, color);
        PixelLabel label{text, area.position, scale, ink};
        label.position.x += static_cast<float>((area.size.width - label.width()) / 2);
        label.position.y += static_cast<float>((area.size.height - 7 * scale) / 2);
        window.draw(label);
    };

    window.clear(background);
    fill(layout.box(0, 1, 2, 2), mint);
    fill(layout.box(0, 3, 2, 2), coral);
    fill(layout.box(2, 3, 2, 2), {1.0f, 0.8f, 0.28f});
    fill(layout.box(3, 0, 2, 2), {0.72f, 0.58f, 1});
    window.draw(PixelLabel{compact ? "PAINT" : "PIXEL PAINTER", layout.position(7, 1), std::max(1, unit / 2), white});
    button(layout.undo, compact ? "Z" : "UNDO", panel, std::empty(painter.history) ? muted : white);
    button(layout.clear, compact ? "C" : "CLEAR", panel, white);
    const auto action = std::chrono::steady_clock::now() < painter.statusUntil ? painter.status : "EXPORT PNG";
    button(layout.save, compact ? "PNG" : action, action == "SAVE ERROR" ? coral : mint, background);

    // The checkerboard, grid and pointer highlight belong to the editor only.
    constexpr int side = Layout::side;
    fill(layout.canvas, {0.91f, 0.92f, 0.97f});

    for (int y = 0; y < side; ++y)
    {
        for (int x = y % 2; x < side; x += 2)
        {
            fill(layout.tile(x, y), {0.83f, 0.85f, 0.92f});
        }
    }

    window.draw(fungl::Sprite{.texture = *painter.texture, .position = layout.canvas.position, .size = layout.canvas.size});

    for (int i = 1; i < side; ++i)
    {
        constexpr fungl::Color grid{0.12f, 0.12f, 0.22f, 0.17f};
        auto vertical = layout.tile(i, 0);
        auto horizontal = layout.tile(0, i);
        vertical.size = {1, layout.canvas.size.height};
        horizontal.size = {layout.canvas.size.width, 1};
        fill(vertical, grid);
        fill(horizontal, grid);
    }

    if (painter.hover)
    {
        auto cursor = layout.tile(*painter.hover % side, *painter.hover / side);
        cursor.outline = {.color = background, .thickness = 2};
        fill(cursor, {1, 1, 1, 0.35f});
    }

    window.draw(PixelLabel{compact ? "VIEW" : "LIVE PREVIEW", layout.position(68, 10), scale, white});

    if (!compact)
    {
        PixelLabel dimensions{"16 X 16", layout.position(109, 10), scale, muted};
        dimensions.position.x -= static_cast<float>(dimensions.width());
        window.draw(dimensions);
    }

    auto preview = layout.preview;
    preview.radius = static_cast<float>(unit);
    fill(preview, {0.24f, 0.25f, 0.38f});
    const int length = (preview.size.height - 4 * unit) / side * side;
    preview.position.x += static_cast<float>((preview.size.width - length) / 2);
    preview.position.y += static_cast<float>((preview.size.height - length) / 2);
    window.draw(fungl::Sprite{.texture = *painter.texture, .position = preview.position, .size = {length, length}});

    window.draw(PixelLabel{"PALETTE", layout.position(68, 41), scale, white});

    for (int i = 0; i < std::ssize(palette); ++i)
    {
        auto swatch = layout.swatch(i);
        swatch.radius = static_cast<float>(unit);
        const auto pixel = palette[i];

        if (i == painter.selected)
        {
            fill(swatch, white);
            const int inset = std::max(1, unit / 3);
            swatch.position.x += static_cast<float>(inset);
            swatch.position.y += static_cast<float>(inset);
            swatch.size = {swatch.size.width - 2 * inset, swatch.size.height - 2 * inset};
            swatch.outline = {.color = background, .thickness = static_cast<float>(scale)};
        }
        else
        {
            swatch.outline = {.color = {1, 1, 1, 0.2f}, .thickness = 1};
        }

        fill(swatch, {pixel.r / 255.0f, pixel.g / 255.0f, pixel.b / 255.0f});
    }

    button(layout.pencil, compact ? "P" : "PENCIL", painter.erasing ? panel : mint, painter.erasing ? white : background);
    button(layout.eraser, compact ? "E" : "ERASER", painter.erasing ? coral : panel, painter.erasing ? background : white);
}
