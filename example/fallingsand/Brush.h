#ifndef FUNGL_EXAMPLE_FALLINGSAND_BRUSH_H
#define FUNGL_EXAMPLE_FALLINGSAND_BRUSH_H

import std;
import fungl;

class Sand;

class Brush
{
public:
    auto handle(const fungl::EventMouse& event) -> void;
    auto handle(const fungl::EventTouch& event) -> void;
    auto reset() -> void;
    auto apply(Sand& sand, const fungl::Rectangle& field) -> void;

private:
    using Button = fungl::EventMouse::Button;
    std::optional<fungl::EventTouch> finger_;
    fungl::Point position_{};
    fungl::Point eraseFrom_{};
    Button button_{Button::Unknown};
    bool held_{};
    bool pressed_{};
};

#endif
