#pragma once

import std;
import fungl;

class Document;
class View;

// Keep composition updates, committed text and editing commands in their original event order.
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

    enum class Command : std::uint8_t
    {
        Open,
        Save,
        SaveAs,
        Close,
        Copy,
        Cut,
        Paste
    };

    using Handler = std::function<void(Command)>;
    using Action = std::variant<std::string, fungl::EventTextEditing, fungl::EventKeyboard, fungl::EventMouse, fungl::EventWindow, Release, Paste>;
    using Redraw = std::function<std::expected<void, fungl::Error>()>;

    Input() = default;
    ~Input() = default;
    Input(const Input&) = delete;
    Input(Input&&) = delete;
    auto operator=(const Input&) -> Input& = delete;
    auto operator=(Input&&) -> Input& = delete;

    // Replace the window's event handlers. Keep this object and the window in place while polling.
    [[nodiscard]] auto start(fungl::Window& window, Redraw redraw) -> std::expected<void, fungl::Error>;
    [[nodiscard]] auto suspended() const -> bool;
    [[nodiscard]] auto take() -> std::vector<Action>;
    [[nodiscard]] static auto apply(Document& document, View& view, std::span<const Action> actions, std::string_view paste,
                                    const Handler& handler = {}) -> std::string_view;

private:
    auto drainPastes() -> void;
    auto key(const fungl::EventKeyboard& event) -> void;
    auto mouse(const fungl::EventMouse& event) -> void;
    auto focus(fungl::Window& window, const fungl::EventWindow& event) -> void;

    std::vector<Action> actions_;
    bool dragging_{};
    bool suspended_{};
};
