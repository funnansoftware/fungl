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
        image = std::move(history.back());
        history.pop_back();
        texture.reset();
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
        auto& pixel = image.pixels().subspan(index, 1).front();

        if (pixel != ink)
        {
            if (!strokeChanged)
            {
                remember();
                strokeChanged = true;
            }

            pixel = ink;
            texture.reset();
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
        if (Layout::contains(layout.swatch(i), point))
        {
            selected = i;
            erasing = false;
            return;
        }
    }

    if (Layout::contains(layout.pencil, point))
    {
        erasing = false;
    }
    else if (Layout::contains(layout.eraser, point))
    {
        erasing = true;
    }
    else if (Layout::contains(layout.undo, point))
    {
        undo();
    }
    else if (Layout::contains(layout.clear, point) && std::ranges::any_of(image.pixels(), [](fungl::Pixel pixel) { return pixel != Transparent; }))
    {
        remember();
        std::ranges::fill(image.pixels(), Transparent);
        texture.reset();
    }
    else if (Layout::contains(layout.save, point))
    {
        save();
    }
}
