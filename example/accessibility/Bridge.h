#pragma once

import std;
import fungl;
import fungl.ui;

namespace accessibility
{
    // Each example owns one fixed set of controls for the life of the window.
    class Bridge
    {
    public:
        using Apply = std::function<std::expected<void, fungl::Error>(const fungl::ui::Reply&)>;

        explicit Bridge(fungl::ui::Controls& controls);
        ~Bridge();
        Bridge(const Bridge&) = delete;
        Bridge(Bridge&&) = delete;
        auto operator=(const Bridge&) -> Bridge& = delete;
        auto operator=(Bridge&&) -> Bridge& = delete;

        [[nodiscard]] auto attach(const fungl::Window& window) -> std::expected<void, fungl::Error>;
        [[nodiscard]] auto publish(const fungl::ui::View& view) -> std::expected<void, fungl::Error>;
        [[nodiscard]] auto dispatch(const fungl::ui::View& view, const Apply& apply) -> std::expected<void, fungl::Error>;
        [[nodiscard]] auto pending() const -> bool;
        auto leave(fungl::ui::TabExit direction) -> void;
        auto announce(const std::string& message) -> void;

    private:
        static auto enqueue(void* owner, unsigned id, bool activate) noexcept -> void;
        [[nodiscard]] auto identify(fungl::ui::Target target) -> unsigned;

        fungl::ui::Controls& controls_;
        void* platform_{};
        fungl::Size publishedSize_{};
        std::vector<fungl::ui::AccessibleNode> published_;
        std::vector<fungl::ui::Target> targets_;
        std::vector<std::pair<unsigned, bool>> requests_;
        std::optional<fungl::Error> error_;
        std::exception_ptr exception_;
    };
}
