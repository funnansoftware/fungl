#ifndef FUNGL_EXAMPLE_PIXELPAINTER_VIEW_H
#define FUNGL_EXAMPLE_PIXELPAINTER_VIEW_H

import fungl;

struct Layout;
struct Painter;

class View
{
public:
    View();
    auto draw(fungl::Window& window, const Layout& layout, const Painter& painter) -> void;

private:
    fungl::RenderList checkerboard_;
    fungl::Text title_;
    fungl::Text undo_;
    fungl::Text clear_;
    fungl::Text save_;
    fungl::Text preview_;
    fungl::Text dimensions_;
    fungl::Text palette_;
    fungl::Text pencil_;
    fungl::Text eraser_;
};

#endif
