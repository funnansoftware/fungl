#include "draw.h"

#include "../common/PixelLabel.h"
#include "Artwork.h"
#include "Layout.h"
#include "Painter.h"

namespace
{
    constexpr fungl::Color Background{.r = 0.085F, .g = 0.086F, .b = 0.15F};
    constexpr fungl::Color Panel{.r = 0.17F, .g = 0.17F, .b = 0.26F};
    constexpr fungl::Color White{.r = 0.96F, .g = 0.95F, .b = 1};
    constexpr fungl::Color Muted{.r = 0.63F, .g = 0.64F, .b = 0.78F};
    constexpr fungl::Color Mint{.r = 0.35F, .g = 0.95F, .b = 0.76F};
    constexpr fungl::Color Coral{.r = 1, .g = 0.4F, .b = 0.48F};

    auto Fill(fungl::Window& window, fungl::Rectangle area, fungl::Color color) -> void
    {
        area.color = color;
        window.draw(area);
    }

    // Round toward zero to keep the preview and labels on whole pixels.
    [[nodiscard]] auto CenterOffset(int space) -> float
    {
        const int offset = space / 2;
        return static_cast<float>(offset);
    }

    // The checkerboard, grid and pointer highlight belong to the editor only.
    auto DrawCanvas(fungl::Window& window, const Layout& layout, const fungl::Texture& texture, std::optional<int> hover) -> void
    {
        constexpr fungl::Color light{.r = 0.91F, .g = 0.92F, .b = 0.97F};
        constexpr fungl::Color dark{.r = 0.83F, .g = 0.85F, .b = 0.92F};
        Fill(window, layout.canvas, light);

        for (int y = 0; y < CanvasSide; ++y)
        {
            for (int x = y % 2; x < CanvasSide; x += 2)
            {
                Fill(window, layout.tile(x, y), dark);
            }
        }

        window.draw(fungl::Sprite{.texture = texture, .position = layout.canvas.position, .size = layout.canvas.size});

        for (int i = 1; i < CanvasSide; ++i)
        {
            constexpr fungl::Color grid{.r = 0.12F, .g = 0.12F, .b = 0.22F, .a = 0.17F};
            auto vertical = layout.tile(i, 0);
            auto horizontal = layout.tile(0, i);
            vertical.size = {.width = 1, .height = layout.canvas.size.height};
            horizontal.size = {.width = layout.canvas.size.width, .height = 1};
            Fill(window, vertical, grid);
            Fill(window, horizontal, grid);
        }

        if (hover)
        {
            constexpr fungl::Color highlight{.r = 1, .g = 1, .b = 1, .a = 0.35F};
            auto cursor = layout.tile(*hover % CanvasSide, *hover / CanvasSide);
            cursor.outline = {.color = Background, .thickness = 2};
            Fill(window, cursor, highlight);
        }
    }

    auto DrawPreview(fungl::Window& window, const Layout& layout, const fungl::Texture& texture) -> void
    {
        constexpr fungl::Color backdrop{.r = 0.24F, .g = 0.25F, .b = 0.38F};
        auto preview = layout.preview;
        preview.radius = static_cast<float>(layout.unit);
        Fill(window, preview, backdrop);
        const int length = ((preview.size.height - (4 * layout.unit)) / CanvasSide) * CanvasSide;
        preview.position.x += CenterOffset(preview.size.width - length);
        preview.position.y += CenterOffset(preview.size.height - length);
        window.draw(fungl::Sprite{.texture = texture, .position = preview.position, .size = {.width = length, .height = length}});
    }

    auto DrawPalette(fungl::Window& window, const Layout& layout, const Painter& painter, int scale) -> void
    {
        for (std::size_t i = 0; i < std::size(Palette); ++i)
        {
            auto swatch = layout.swatch(i);
            swatch.radius = static_cast<float>(layout.unit);

            if (i == painter.selected)
            {
                Fill(window, swatch, White);
                const int inset = std::max(1, layout.unit / 3);
                swatch.position.x += static_cast<float>(inset);
                swatch.position.y += static_cast<float>(inset);
                swatch.size.width -= 2 * inset;
                swatch.size.height -= 2 * inset;
                swatch.outline = {.color = Background, .thickness = static_cast<float>(scale)};
            }
            else
            {
                constexpr fungl::Color border{.r = 1, .g = 1, .b = 1, .a = 0.2F};
                swatch.outline = {.color = border, .thickness = 1};
            }

            constexpr float channelMax = 255.0F;
            const auto pixel = Palette.at(i);
            Fill(window, swatch,
                 {.r = static_cast<float>(pixel.r) / channelMax,
                  .g = static_cast<float>(pixel.g) / channelMax,
                  .b = static_cast<float>(pixel.b) / channelMax});
        }
    }
}

auto Draw(fungl::Window& window, const Layout& layout, const Painter& painter) -> void
{
    if (!painter.texture)
    {
        return;
    }

    const auto& texture = *painter.texture;
    const int unit = layout.unit;
    const int scale = std::max(1, (unit + 2) / 4);
    const bool compact = unit < 3;
    const auto button = [&](fungl::Rectangle area, fungl::Color color, std::string_view text, fungl::Color ink)
    {
        constexpr int glyphHeight = 7;
        area.radius = static_cast<float>(unit);
        Fill(window, area, color);
        PixelLabel label{.text = text, .position = area.position, .scale = scale, .color = ink};
        label.position.x += CenterOffset(area.size.width - label.width());
        label.position.y += CenterOffset(area.size.height - (glyphHeight * scale));
        window.draw(label);
    };

    window.clear(Background);
    constexpr fungl::Size dot{.width = 2, .height = 2};
    constexpr fungl::Color gold{.r = 1, .g = 0.8F, .b = 0.28F};
    constexpr fungl::Color violet{.r = 0.72F, .g = 0.58F, .b = 1};
    Fill(window, layout.box(0, 1, dot), Mint);
    Fill(window, layout.box(0, 3, dot), Coral);
    Fill(window, layout.box(2, 3, dot), gold);
    Fill(window, layout.box(3, 0, dot), violet);
    constexpr int titleLeft = 7;
    window.draw(PixelLabel{
        .text = compact ? "PAINT" : "PIXEL PAINTER", .position = layout.position(titleLeft, 1), .scale = std::max(1, unit / 2), .color = White});
    button(layout.undo, Panel, compact ? "Z" : "UNDO", std::empty(painter.history) ? Muted : White);
    button(layout.clear, Panel, compact ? "C" : "CLEAR", White);
    const auto action = std::chrono::steady_clock::now() < painter.statusUntil ? painter.status : "EXPORT PNG";
    button(layout.save, action == "SAVE ERROR" ? Coral : Mint, compact ? "PNG" : action, Background);
    DrawCanvas(window, layout, texture, painter.hover);

    const fungl::Point heading{.x = layout.preview.position.x, .y = layout.canvas.position.y};
    window.draw(PixelLabel{.text = compact ? "VIEW" : "LIVE PREVIEW", .position = heading, .scale = scale, .color = White});

    if (!compact)
    {
        PixelLabel dimensions{.text = "16 X 16", .position = heading, .scale = scale, .color = Muted};
        dimensions.position.x += static_cast<float>(layout.preview.size.width - dimensions.width());
        window.draw(dimensions);
    }

    DrawPreview(window, layout, texture);

    constexpr int paletteTop = 41;
    constexpr int paletteLeft = 68;
    window.draw(PixelLabel{.text = "PALETTE", .position = layout.position(paletteLeft, paletteTop), .scale = scale, .color = White});
    DrawPalette(window, layout, painter, scale);
    button(layout.pencil, painter.erasing ? Panel : Mint, compact ? "P" : "PENCIL", painter.erasing ? White : Background);
    button(layout.eraser, painter.erasing ? Coral : Panel, compact ? "E" : "ERASER", painter.erasing ? Background : White);
}
