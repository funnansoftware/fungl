#pragma once

import std;
import fungl;

#include "Artwork.h"
#include "Layout.h"
#include "exportPng.h"

struct Painter
{
    fungl::Image image;
    std::optional<fungl::Texture> texture;
    std::deque<fungl::Image> history;
    int selected{7};
    bool erasing{};
    std::optional<int> hover;
    std::optional<int> previous;
    fungl::Pixel ink{};
    bool strokeChanged{};
    std::string_view status;
    std::chrono::steady_clock::time_point statusUntil{};

    explicit Painter(fungl::Image initial) : image{std::move(initial)}
    {
    }

    // An image is only 1 KiB. Keep one snapshot per stroke, including for Clear.
    auto remember() -> void
    {
        history.push_back(image);

        if (std::size(history) > 32)
        {
            history.pop_front();
        }
    }

    auto undo() -> void
    {
        previous.reset();

        if (!std::empty(history))
        {
            image = std::move(history.back());
            history.pop_back();
            texture.reset();
        }
    }

    auto save() -> void
    {
        auto result = exportPng(image);
        statusUntil = std::chrono::steady_clock::now() + std::chrono::seconds{2};
        status = "EXPORTED";

        if (!result)
        {
            status = "SAVE ERROR";
            std::cerr << result.error().message << '\n';
        }
    }

    auto endStroke() -> void
    {
        previous.reset();
        hover.reset();
    }

    auto move(const Layout& layout, fungl::Point point) -> void
    {
        hover = layout.cell(point);

        if (!hover || !previous)
        {
            previous.reset();
            return;
        }

        // Fill skipped cells when the pointer moves faster than the event rate.
        constexpr int side = Layout::side;
        const int x = *previous % side;
        const int y = *previous / side;
        const int dx = *hover % side - x;
        const int dy = *hover / side - y;
        const int steps = std::max({1, std::abs(dx), std::abs(dy)});

        for (int i = 1; i <= steps; ++i)
        {
            const float t = static_cast<float>(i) / static_cast<float>(steps);
            const int column = x + static_cast<int>(std::round(dx * t));
            const int row = y + static_cast<int>(std::round(dy * t));
            auto& pixel = image.pixels()[static_cast<std::size_t>(row * side + column)];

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

    auto press(const Layout& layout, fungl::Point point, bool rightClick = false) -> void
    {
        previous = layout.cell(point);
        hover = previous;

        if (previous)
        {
            ink = erasing || rightClick ? transparent : palette[selected];
            strokeChanged = false;
            move(layout, point);
            return;
        }

        if (rightClick)
        {
            return;
        }

        for (int i = 0; i < std::ssize(palette); ++i)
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
        else if (Layout::contains(layout.clear, point) && std::ranges::any_of(image.pixels(), [](auto pixel) { return pixel != transparent; }))
        {
            remember();
            std::ranges::fill(image.pixels(), transparent);
            texture.reset();
        }
        else if (Layout::contains(layout.save, point))
        {
            save();
        }
    }
};
