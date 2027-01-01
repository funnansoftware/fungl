#pragma once

import std;
import fungl;

// Artwork slots resolved by the toolbar's layout, in whole window units.
struct Layout
{
    int unit{};
    fungl::Point logo{};
    fungl::Rectangle canvas{};
    fungl::Rectangle preview{};

    [[nodiscard]] auto tile(int x, int y) const -> fungl::Rectangle;
    [[nodiscard]] auto cell(fungl::Point point) const -> std::optional<int>;
};
