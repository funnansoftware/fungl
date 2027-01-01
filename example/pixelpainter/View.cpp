#include "View.h"

#include "Artwork.h"
#include "Colors.h"
#include "Layout.h"
#include "Painter.h"

namespace
{
    auto Fill(fungl::RenderTarget& window, fungl::Rectangle area, fungl::Color color) -> void
    {
        area.color = color;
        window.draw(area);
    }

    // Round toward zero to keep the preview on whole pixels.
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
    auto DrawGrid(fungl::RenderTarget& window, const Layout& layout, std::optional<int> hover) -> void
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
            cursor.outline = {.color = paint::Background, .thickness = 2};
            Fill(window, cursor, highlight);
        }
    }

    auto DrawPreview(fungl::RenderTarget& window, const Layout& layout, const fungl::Texture& texture, fungl::TextureRect source) -> void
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

auto View::draw(fungl::RenderTarget& window, const Layout& layout, const Painter& painter, const fungl::Texture& artwork) -> void
{
    window.clear(paint::Background);
    const auto dot = [&](int x, int y, fungl::Color color)
    {
        const auto side = 2 * layout.unit;
        const fungl::Point offset{.x = static_cast<float>(x * layout.unit), .y = static_cast<float>(y * layout.unit)};
        window.draw(fungl::Rectangle{.position = layout.logo + offset, .size = {.width = side, .height = side}, .color = color});
    };
    constexpr fungl::Color violet{.r = 0.72F, .g = 0.58F, .b = 1};
    dot(0, 1, paint::Mint);
    dot(0, 3, paint::Coral);
    dot(2, 3, paint::Gold);
    dot(3, 0, violet);

    const auto canvas = ArtworkView(layout.canvas.position, layout.canvas.size.width / CanvasSide);
    window.draw(checkerboard_, canvas);
    window.draw(fungl::Sprite{.texture = artwork}, canvas);
    DrawGrid(window, layout, painter.hover);
    DrawPreview(window, layout, artwork, painter.previewSource());
}
