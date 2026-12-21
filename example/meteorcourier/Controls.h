#ifndef FUNGL_EXAMPLE_METEORCOURIER_CONTROLS_H
#define FUNGL_EXAMPLE_METEORCOURIER_CONTROLS_H

import std;
import fungl;

class Controls
{
public:
    auto handle(const fungl::EventKeyboard& event) -> void;
    auto handle(const fungl::EventGamepad& event) -> void;
    auto reset() -> void;

    // Consume each request once, even if the button is still held.
    [[nodiscard]] auto takeStart() -> bool;
    [[nodiscard]] auto takePause() -> bool;
    [[nodiscard]] auto direction() const -> fungl::Point;

private:
    using Key = fungl::EventKeyboard::Key;
    using Button = fungl::EventGamepad::Button;

    bool start_{};
    bool pause_{};
    std::set<Key> keys_;
    std::set<Button> buttons_;
    std::optional<std::uint32_t> device_;
    fungl::Point stick_{};

    auto selectGamepad(std::optional<std::uint32_t> id) -> void;
};

#endif
