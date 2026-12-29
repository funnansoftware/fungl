#include "Painter.h"

#include "Artwork.h"
#include "Layout.h"
#include "exportPng.h"

namespace
{
    constexpr fungl::Pixel Transparent{.a = 0};
}

Painter::Painter(fungl::Image initial) : image{std::move(initial)}
{
}

auto Painter::previewSource() const -> fungl::TextureRect
{
    constexpr int tilesPerSide = 3;
    const int side = tiledPreview ? tilesPerSide * CanvasSide : CanvasSide;
    return {.width = side, .height = side};
}

auto Painter::togglePreview() -> void
{
    tiledPreview = !tiledPreview;
}

auto Painter::markDirty(int x, int y) -> void
{
    if (!dirty)
    {
        dirty = fungl::TextureRect{.x = x, .y = y, .width = 1, .height = 1};
        return;
    }

    const int right = std::max(dirty->x + dirty->width, x + 1);
    const int bottom = std::max(dirty->y + dirty->height, y + 1);
    dirty->x = std::min(dirty->x, x);
    dirty->y = std::min(dirty->y, y);
    dirty->width = right - dirty->x;
    dirty->height = bottom - dirty->y;
}

// Clear and Undo replace the whole image, but may only change a few cells.
auto Painter::markDifferences(const fungl::Image& other) -> void
{
    for (const auto& [index, pixel, previousPixel] : std::views::zip(std::views::iota(0), image.pixels(), other.pixels()))
    {
        if (pixel != previousPixel)
        {
            markDirty(index % CanvasSide, index / CanvasSide);
        }
    }
}

// An image is only 1 KiB. Keep one snapshot per stroke, including for Clear.
auto Painter::remember() -> void
{
    constexpr std::size_t historyLimit = 32;
    history.push_back(image);

    if (std::size(history) > historyLimit)
    {
        history.pop_front();
    }
}

auto Painter::undo() -> void
{
    previous.reset();

    if (!std::empty(history))
    {
        markDifferences(history.back());
        image = std::move(history.back());
        history.pop_back();
    }
}

auto Painter::save() -> void
{
    const auto result = ExportPng(image);
    statusUntil = std::chrono::steady_clock::now() + std::chrono::seconds{2};
    status = "EXPORTED";

    if (!result)
    {
        status = "SAVE ERROR";
        std::cerr << result.error().message << '\n';
    }
}

auto Painter::endStroke() -> void
{
    previous.reset();
    hover.reset();
}

auto Painter::move(const Layout& layout, fungl::Point point) -> void
{
    hover = layout.cell(point);

    if (!hover || !previous)
    {
        previous.reset();
        return;
    }

    // Fill skipped cells when the pointer moves faster than the event rate.
    constexpr int side = CanvasSide;
    const int x = *previous % side;
    const int y = *previous / side;
    const int dx = (*hover % side) - x;
    const int dy = (*hover / side) - y;
    const int steps = std::max({1, std::abs(dx), std::abs(dy)});

    for (int i = 1; i <= steps; ++i)
    {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        const int column = x + static_cast<int>(std::round(static_cast<float>(dx) * t));
        const int row = y + static_cast<int>(std::round(static_cast<float>(dy) * t));
        // Both endpoints lie inside the canvas, so every interpolated point does too.
        const auto index = (static_cast<std::size_t>(row) * side) + static_cast<std::size_t>(column);
        auto& pixel = image.pixels()[index];

        if (pixel != ink)
        {
            if (!strokeChanged)
            {
                remember();
                strokeChanged = true;
            }

            pixel = ink;
            markDirty(column, row);
        }
    }

    previous = hover;
}

auto Painter::press(const Layout& layout, fungl::Point point, bool rightClick) -> void
{
    previous = layout.cell(point);
    hover = previous;

    if (previous)
    {
        ink = (erasing || rightClick) ? Transparent : Palette.at(selected);
        strokeChanged = false;
        move(layout, point);
        return;
    }

    if (rightClick)
    {
        return;
    }

    for (std::size_t i = 0; i < std::size(Palette); ++i)
    {
        if (layout.swatch(i).bounds().contains(point))
        {
            selected = i;
            erasing = false;
            return;
        }
    }

    if (layout.preview.bounds().contains(point) || layout.previewToggle.bounds().contains(point))
    {
        togglePreview();
    }
    else if (layout.pencil.bounds().contains(point))
    {
        erasing = false;
    }
    else if (layout.eraser.bounds().contains(point))
    {
        erasing = true;
    }
    else if (layout.undo.bounds().contains(point))
    {
        undo();
    }
    else if (layout.clear.bounds().contains(point) && std::ranges::any_of(image.pixels(), [](fungl::Pixel pixel) { return pixel != Transparent; }))
    {
        remember();
        std::ranges::fill(image.pixels(), Transparent);
        markDifferences(history.back());
    }
    else if (layout.save.bounds().contains(point))
    {
        save();
    }
}
