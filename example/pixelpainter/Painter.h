#ifndef FUNGL_EXAMPLE_PIXELPAINTER_PAINTER_H
#define FUNGL_EXAMPLE_PIXELPAINTER_PAINTER_H

import std;
import fungl;

struct Layout;

struct Painter
{
    static constexpr std::size_t RedSwatch = 7;

    explicit Painter(fungl::Image initial);

    fungl::Image image;
    std::optional<fungl::Texture> texture;
    std::deque<fungl::Image> history;
    std::size_t selected{RedSwatch};
    bool erasing{};
    std::optional<int> hover;
    std::optional<int> previous;
    fungl::Pixel ink{};
    bool strokeChanged{};
    std::string_view status;
    std::chrono::steady_clock::time_point statusUntil;

    auto undo() -> void;
    auto save() -> void;
    auto endStroke() -> void;
    auto move(const Layout& layout, fungl::Point point) -> void;
    auto press(const Layout& layout, fungl::Point point, bool rightClick = false) -> void;

private:
    auto remember() -> void;
};

#endif
