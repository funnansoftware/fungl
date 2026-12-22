#ifndef FUNGL_EXAMPLE_METEORCOURIER_VIEW_H
#define FUNGL_EXAMPLE_METEORCOURIER_VIEW_H

import std;
import fungl;

struct Flight;
struct Ship;

class View
{
public:
    View(fungl::Window& window, const fungl::Texture& sky, const Ship& ship, const fungl::Texture& sheet);
    View(const View&) = delete;
    View(View&&) = delete;
    auto operator=(const View&) -> View& = delete;
    auto operator=(View&&) -> View& = delete;
    ~View() = default;

    auto draw(const Flight& state, fungl::Size size, float time, std::string_view notice) -> void;

private:
    fungl::Window& window_;
    const fungl::Texture& sky_;
    const Ship& ship_;
    const fungl::Texture& sheet_;
    float time_{};
    float scale_{1};
    fungl::Point origin_{};
    fungl::Text meteor_;
    fungl::Text courier_;
    fungl::Text instructions_;
    fungl::Text controls_;
    fungl::Text notice_;
    fungl::Text prompt_;
    fungl::Text dock_;
    fungl::Text hull_;
    fungl::Text objective_;
    fungl::Text cargo_;
    fungl::Text heading_;
    fungl::Text score_;

    [[nodiscard]] auto pixels(float length) const -> int;
    [[nodiscard]] auto point(fungl::Point world) const -> fungl::Point;
    auto panel(fungl::Point center, float width, float height, fungl::Color color) const -> void;
    auto label(fungl::Text& line, fungl::Point center, float height, fungl::Color color) const -> void;
    auto sprite(fungl::TextureRect frame, float diameter, fungl::Point center, float angle = 0) const -> void;
    auto stars() const -> void;
    auto rocket(fungl::Point center, float diameter, float bank) const -> void;
    auto prompt(std::string_view action, float y) -> void;
    auto title(std::string_view notice) -> void;
    auto flight(const Flight& state) -> void;
    auto result(const Flight& state) -> void;
};

#endif
