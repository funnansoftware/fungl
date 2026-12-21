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

    [[nodiscard]] auto pixels(float length) const -> int;
    [[nodiscard]] auto point(fungl::Point world) const -> fungl::Point;
    auto panel(fungl::Point center, float width, float height, fungl::Color color) const -> void;
    auto label(std::string_view text, fungl::Point center, float height, fungl::Color color) const -> void;
    auto sprite(fungl::TextureRect frame, float diameter, fungl::Point center, float angle = 0) const -> void;
    auto stars() const -> void;
    auto rocket(fungl::Point center, float diameter, float bank) const -> void;
    auto prompt(std::string_view action, float y) const -> void;
    auto title(std::string_view notice) const -> void;
    auto flight(const Flight& state) const -> void;
    auto result(const Flight& state) const -> void;
};

#endif
