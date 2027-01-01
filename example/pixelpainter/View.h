#pragma once

import fungl;

struct Layout;
struct Painter;

class View
{
public:
    View();
    auto draw(fungl::RenderTarget& window, const Layout& layout, const Painter& painter, const fungl::Texture& artwork) -> void;

private:
    fungl::RenderList checkerboard_;
};
