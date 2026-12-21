#ifndef FUNGL_EXAMPLE_COMMON_PIXEL_LABEL_H
#define FUNGL_EXAMPLE_COMMON_PIXEL_LABEL_H

import std;
import fungl;

// A small bitmap alphabet shared by the two pixel art examples.
struct PixelLabel
{
    std::string_view text;
    fungl::Point position;
    int scale{};
    fungl::Color color;

    [[nodiscard]] auto width() const -> int;
    auto draw(fungl::DrawList& list) const -> void;
};

#endif
