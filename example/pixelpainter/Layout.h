#ifndef FUNGL_EXAMPLE_PIXELPAINTER_LAYOUT_H
#define FUNGL_EXAMPLE_PIXELPAINTER_LAYOUT_H

import std;
import fungl;

// Drawing and hit testing use the same rectangles, measured in whole window units.
struct Layout
{
    explicit Layout(fungl::Size size);

    int unit;
    int left;
    int top;
    fungl::Rectangle canvas;
    fungl::Rectangle preview;
    fungl::Rectangle pencil;
    fungl::Rectangle eraser;
    fungl::Rectangle undo;
    fungl::Rectangle clear;
    fungl::Rectangle save;

    [[nodiscard]] auto position(int x, int y) const -> fungl::Point;
    [[nodiscard]] auto box(int x, int y, fungl::Size size) const -> fungl::Rectangle;
    [[nodiscard]] auto tile(int x, int y) const -> fungl::Rectangle;
    [[nodiscard]] auto swatch(std::size_t index) const -> fungl::Rectangle;
    [[nodiscard]] static auto contains(const fungl::Rectangle& area, fungl::Point point) -> bool;
    [[nodiscard]] auto cell(fungl::Point point) const -> std::optional<int>;
};

#endif
