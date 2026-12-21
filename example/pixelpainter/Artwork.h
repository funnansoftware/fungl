#ifndef FUNGL_EXAMPLE_PIXELPAINTER_ARTWORK_H
#define FUNGL_EXAMPLE_PIXELPAINTER_ARTWORK_H

import std;
import fungl;

inline constexpr int CanvasSide = 16;

extern const std::array<fungl::Pixel, 18> Palette;
[[nodiscard]] auto MakeRocket() -> std::expected<fungl::Image, fungl::Error>;

#endif
