#pragma once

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

    struct Stroke
    {
        Button button{Button::Unknown};
        fungl::Point start{};
        fungl::Point position{};
    };

    auto press(Button button, fungl::Point position) -> void;
    static auto paint(Sand& sand, const fungl::Rectangle& field, const Stroke& stroke) -> void;

    std::optional<fungl::EventTouch> finger_;
    std::vector<Stroke> pending_;
    Stroke current_;
    bool held_{};
    bool pressed_{};
};
