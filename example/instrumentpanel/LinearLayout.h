#pragma once

import std;
import fungl;

#include "LayoutSize.h"

namespace panel
{
    struct LinearLayout
    {
        enum class Direction : std::uint8_t
        {
            Row,
            Column
        };

        enum class Align : std::uint8_t
        {
            Start,
            Center,
            End
        };

        struct Padding
        {
            float left{};
            float top{};
            float right{};
            float bottom{};
        };

        Direction direction{Direction::Row};
        Padding padding{};
        float spacing{};
        Align main{Align::Start};
        Align cross{Align::Center};

        // Use nonnegative padding and spacing. A measured row or column can
        // itself be a child of another layout.
        [[nodiscard]] auto measure(std::span<const LayoutSize> children) const -> LayoutSize;

        // Children grow or shrink along the row or column. Across it, each
        // child fills the available space up to its maximum and then aligns.
        template <std::size_t Count>
        [[nodiscard]] auto arrange(fungl::Bounds area, const std::array<LayoutSize, Count>& children) const -> std::array<fungl::Bounds, Count>
        {
            std::array<fungl::Bounds, Count> boxes{};
            arrange(area, children, boxes);
            return boxes;
        }

    private:
        auto arrange(fungl::Bounds area, std::span<const LayoutSize> children, std::span<fungl::Bounds> boxes) const -> void;
    };
}
