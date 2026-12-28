#pragma once

import std;
import fungl;

// Keep committed text and editing commands in their original event order.
class Input
{
public:
    struct Paste
    {
        std::string text;
    };

    struct Release
    {
    };

    using Action = std::variant<std::string, fungl::EventKeyboard, fungl::EventMouse, Release, Paste>;
    using Redraw = std::function<std::expected<void, fungl::Error>()>;

    Input() = default;
    ~Input() = default;
    Input(const Input&) = delete;
    Input(Input&&) = delete;
    auto operator=(const Input&) -> Input& = delete;
    auto operator=(Input&&) -> Input& = delete;

    // Replace the window's event handlers. Keep this object and the window in place while polling.
    [[nodiscard]] auto start(fungl::Window& window, Redraw redraw) -> std::expected<void, fungl::Error>;
    [[nodiscard]] auto take(const fungl::Window& window) -> std::vector<Action>;

private:
    auto drainPastes() -> void;
    auto text(const fungl::EventText& event) -> void;
    auto key(const fungl::EventKeyboard& event) -> void;
    auto mouse(const fungl::EventMouse& event) -> void;
    auto focus(fungl::Window& window, const fungl::EventWindow& event) -> void;

    std::vector<Action> actions_;
    bool dragging_{};
};
