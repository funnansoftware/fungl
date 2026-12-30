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

// Keep pending edits until the upload succeeds.
auto Painter::upload() -> std::expected<fungl::Texture, fungl::Error>
{
    if (!texture)
    {
        auto created = fungl::Texture::create(image, {.wrap = fungl::TextureWrap::Repeat});

        if (!created)
        {
            return std::unexpected{std::move(created.error())};
        }

        texture = std::move(*created);
    }
    else if (dirty)
    {
        if (auto updated = texture->update(image, *dirty); !updated)
        {
            return std::unexpected{std::move(updated.error())};
        }
    }

    dirty.reset();
    return *texture;
}

auto Painter::capturePreview() -> std::expected<fungl::Image, fungl::Error>
{
    // The export event can follow a stroke before the next window draw.
    auto uploaded = upload();

    if (!uploaded)
    {
        return std::unexpected{std::move(uploaded.error())};
    }

    // Both preview modes scale by a whole number of pixels, independent of the window.
    constexpr fungl::Size size{.width = 192, .height = 192};
    auto target = fungl::RenderTexture::create(size);

    if (!target)
    {
        return std::unexpected{std::move(target.error())};
    }

    target->clear({.a = 0});
    target->draw(fungl::Sprite{.texture = std::move(*uploaded), .size = size, .source = previewSource()});

    if (auto displayed = target->display(); !displayed)
    {
        return std::unexpected{std::move(displayed.error())};
    }

    return target->capture();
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
    showSaveResult(ExportPng(image, Png::Artwork), "EXPORTED");
}

auto Painter::savePreview() -> void
{
    const auto result = capturePreview().and_then([](const fungl::Image& preview) { return ExportPng(preview, Png::Preview); });
    showSaveResult(result, "VIEW SAVED");
}

auto Painter::saveScreenshot(const fungl::Window& window) -> void
{
    const auto result = window.capture().and_then([](const fungl::Image& frame) { return ExportPng(frame, Png::Screenshot); });
    showSaveResult(result, "SHOT SAVED");
}

auto Painter::showSaveResult(const std::expected<void, fungl::Error>& result, std::string_view success) -> void
{
    statusUntil = std::chrono::steady_clock::now() + std::chrono::seconds{2};
    status = success;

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
    else if (layout.savePreview.bounds().contains(point))
    {
        savePreview();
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
