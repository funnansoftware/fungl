#include "Painter.h"

#include "Artwork.h"
#include "Layout.h"

namespace
{
    constexpr fungl::Pixel Transparent{.a = 0};
}

Painter::Painter(fungl::Image initial, Announce onSave) : image{std::move(initial)}, announce{std::move(onSave)}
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
    showSaveResult(exportPng(image, Png::Artwork), "EXPORTED");
}

auto Painter::opened(std::expected<fungl::Image, fungl::Error> loaded) -> void
{
    if (!loaded)
    {
        finishDialog(std::unexpected{std::move(loaded.error())});
        return;
    }

    if (loaded->size() != fungl::Size{.width = CanvasSide, .height = CanvasSide})
    {
        finishDialog(std::unexpected{fungl::Error{.code = fungl::ErrorCode::InvalidImage, .message = "Choose a 16 x 16 PNG."}});
        return;
    }

    if (!std::ranges::equal(image.pixels(), loaded->pixels()))
    {
        endStroke();
        remember();
        markDifferences(*loaded);
        image = std::move(*loaded);
    }

    finishDialog(true);
}

auto Painter::finishDialog(std::expected<bool, fungl::Error> result) -> void
{
    const bool opening = dialog == FileDialog::Mode::Open;
    dialog.reset();
    statusUntil = std::chrono::steady_clock::now() + std::chrono::seconds{2};
    const char* notice{};

    if (!result)
    {
        status = opening ? "OPEN ERROR" : "SAVE ERROR";
        notice = opening ? "PNG open failed" : "PNG save failed";
        std::cerr << result.error().message << '\n';
    }
    else if (!*result)
    {
        status = "CANCELED";
        notice = opening ? "Open canceled" : "Save canceled";
    }
    else
    {
        status = opening ? "OPENED" : "SAVED";
        notice = opening ? "PNG opened" : "PNG saved";
    }

    if (announce)
    {
        announce(notice);
    }
}

auto Painter::savePreview() -> void
{
    const auto result = capturePreview().and_then([this](const fungl::Image& preview) { return exportPng(preview, Png::Preview); });
    showSaveResult(result, "VIEW SAVED");
}

auto Painter::saveScreenshot(const fungl::Window& window) -> void
{
    const auto result = window.capture().and_then([this](const fungl::Image& frame) { return exportPng(frame, Png::Screenshot); });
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

    if (announce)
    {
        announce(result ? "PNG exported" : "PNG export failed");
    }
}

auto Painter::endStroke() -> void
{
    previous.reset();
    hover.reset();
}

auto Painter::drag(const Layout& layout, fungl::Point point) -> void
{
    hover = layout.cell(point);

    if (!hover)
    {
        previous.reset();
        return;
    }

    // Re-entering the canvas starts a new segment in the same undo step.
    const int origin = previous.value_or(*hover);
    constexpr int side = CanvasSide;
    const int x = origin % side;
    const int y = origin / side;
    const int dx = (*hover % side) - x;
    const int dy = (*hover / side) - y;
    const int steps = std::max({1, std::abs(dx), std::abs(dy)});

    // Fill skipped cells when the pointer moves faster than the event rate.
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
        drag(layout, point);
        return;
    }

    if (!rightClick && layout.preview.bounds().contains(point))
    {
        togglePreview();
    }
}

auto Painter::clear() -> void
{
    if (std::ranges::any_of(image.pixels(), [](fungl::Pixel pixel) { return pixel != Transparent; }))
    {
        remember();
        std::ranges::fill(image.pixels(), Transparent);
        markDifferences(history.back());
    }
}
