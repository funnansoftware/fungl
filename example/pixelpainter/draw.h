#ifndef FUNGL_EXAMPLE_PIXELPAINTER_DRAW_H
#define FUNGL_EXAMPLE_PIXELPAINTER_DRAW_H

import fungl;

struct Layout;
struct Painter;

auto Draw(fungl::Window& window, const Layout& layout, const Painter& painter) -> void;

#endif
