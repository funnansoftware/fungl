#pragma once

import fungl;

struct Layout;
struct Painter;

class View
{
public:
    View();
    auto draw(fungl::Window& window, const Layout& layout, const Painter& painter, const fungl::Texture& artwork) -> void;

private:
    fungl::RenderList checkerboard_;
    fungl::Text title_;
    fungl::Text undo_;
    fungl::Text clear_;
    fungl::Text save_;
    fungl::Text preview_;
    fungl::Text previewToggle_;
    fungl::Text savePreview_;
    fungl::Text palette_;
    fungl::Text pencil_;
    fungl::Text eraser_;
};
