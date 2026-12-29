#include "View.h"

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

    [[nodiscard]] auto ArtworkView(fungl::Point position, int cellSize) -> fungl::RenderState
    {
        const auto scale = static_cast<float>(cellSize);
        return {.transform = fungl::Transform2D::translation(position) * fungl::Transform2D::scaling(scale, scale)};
    }

    // Keep the grid and cursor strokes the same width at every zoom level.
    auto DrawGrid(fungl::Window& window, const Layout& layout, std::optional<int> hover) -> void
    {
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

    auto DrawPreview(fungl::Window& window, const Layout& layout, const fungl::Texture& texture, fungl::TextureRect source) -> void
    {
        constexpr fungl::Color backdrop{.r = 0.24F, .g = 0.25F, .b = 0.38F};
        auto preview = layout.preview;
        preview.radius = static_cast<float>(layout.unit);
        Fill(window, preview, backdrop);

        // Fit whole pixels where possible. Even in a tiny window, give each tile the same size.
        const int available = preview.size.height - (4 * layout.unit);
        const int step = available < source.width ? source.width / CanvasSide : source.width;
        const int length = available - (available % step);
        preview.position.x += CenterOffset(preview.size.width - length);
        preview.position.y += CenterOffset(preview.size.height - length);
        window.draw(fungl::Sprite{.texture = texture, .position = preview.position, .size = {.width = length, .height = length}, .source = source});
    }

    auto DrawPalette(fungl::Window& window, const Layout& layout, const Painter& painter, int scale) -> void
    {
        for (auto&& [i, pixel] : std::views::zip(std::views::iota(0UZ), Palette))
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
            Fill(window, swatch,
                 {.r = static_cast<float>(pixel.r) / channelMax,
                  .g = static_cast<float>(pixel.g) / channelMax,
                  .b = static_cast<float>(pixel.b) / channelMax});
        }
    }
}

View::View()
{
    // Build the checkerboard once, with one tile per image pixel.
    constexpr fungl::Color light{.r = 0.91F, .g = 0.92F, .b = 0.97F};
    constexpr fungl::Color dark{.r = 0.83F, .g = 0.85F, .b = 0.92F};
    std::ignore = checkerboard_.add(fungl::Rectangle{.size = {.width = CanvasSide, .height = CanvasSide}, .color = light});
    fungl::Rectangle tile{.size = {.width = 1, .height = 1}, .color = dark};

    for (int y = 0; y < CanvasSide; ++y)
    {
        for (int x = y % 2; x < CanvasSide; x += 2)
        {
            tile.position = {.x = static_cast<float>(x), .y = static_cast<float>(y)};
            std::ignore = checkerboard_.add(tile);
        }
    }
}

auto View::draw(fungl::Window& window, const Layout& layout, const Painter& painter) -> void
{
    if (!painter.texture)
    {
        return;
    }

    const int unit = layout.unit;
    const int scale = std::max(1, (unit + 2) / 4);
    const bool compact = unit < 3;
    const auto button = [&](fungl::Rectangle area, fungl::Color color, fungl::Text& label, fungl::Color ink)
    {
        area.radius = static_cast<float>(unit);
        Fill(window, area, color);
        label.position = area.position;
        label.scale = scale;
        label.color = ink;

        if (const auto size = label.size())
        {
            label.position.x += CenterOffset(area.size.width - size->width);
            label.position.y += CenterOffset(area.size.height - size->height);
        }

        // Always draw so display() can report a text preparation failure.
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
    title_.text = compact ? "PAINT" : "PIXEL PAINTER";
    title_.position = layout.position(titleLeft, 1);
    title_.scale = std::max(1, unit / 2);
    title_.color = White;
    window.draw(title_);
    undo_.text = compact ? "Z" : "UNDO";
    button(layout.undo, Panel, undo_, std::empty(painter.history) ? Muted : White);
    clear_.text = compact ? "C" : "CLEAR";
    button(layout.clear, Panel, clear_, White);
    const auto action = std::chrono::steady_clock::now() < painter.statusUntil ? painter.status : "EXPORT PNG";
    save_.text = compact ? "PNG" : action;
    button(layout.save, action == "SAVE ERROR" ? Coral : Mint, save_, Background);

    const auto canvas = ArtworkView(layout.canvas.position, layout.canvas.size.width / CanvasSide);
    window.draw(checkerboard_, canvas);
    window.draw(fungl::Sprite{.texture = *painter.texture}, canvas);
    DrawGrid(window, layout, painter.hover);

    const std::string_view heading = painter.tiledPreview ? "3X3 PREVIEW" : "16X16 VIEW";
    preview_.text = compact ? "VIEW" : heading;
    preview_.position = {.x = layout.preview.position.x, .y = layout.previewToggle.position.y};
    preview_.scale = scale;
    preview_.color = White;

    if (const auto size = preview_.size())
    {
        preview_.position.y += CenterOffset(layout.previewToggle.size.height - size->height);
    }

    window.draw(preview_);
    previewToggle_.text = compact ? "T" : "TILE [T]";
    button(layout.previewToggle, painter.tiledPreview ? Mint : Panel, previewToggle_, painter.tiledPreview ? Background : White);
    DrawPreview(window, layout, *painter.texture, painter.previewSource());

    constexpr int paletteTop = 41;
    constexpr int paletteLeft = 68;
    palette_.text = "PALETTE";
    palette_.position = layout.position(paletteLeft, paletteTop);
    palette_.scale = scale;
    palette_.color = White;
    window.draw(palette_);
    DrawPalette(window, layout, painter, scale);
    pencil_.text = compact ? "P" : "PENCIL";
    button(layout.pencil, painter.erasing ? Panel : Mint, pencil_, painter.erasing ? White : Background);
    eraser_.text = compact ? "E" : "ERASER";
    button(layout.eraser, painter.erasing ? Coral : Panel, eraser_, painter.erasing ? Background : White);
}
