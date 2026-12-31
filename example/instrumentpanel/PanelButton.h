#pragma once

import std;
import fungl;
import fungl.scene;

namespace panel
{
    // Both the toolbar and portal controls have a single pickable leaf.
    // Layout can move it independently of the captured appearance.
    class PanelButton
    {
    public:
        struct State
        {
            bool hovered{};
            bool pressed{};
            bool focused{};

            constexpr auto operator==(const State&) const noexcept -> bool = default;
        };

        [[nodiscard]] auto arrange(fungl::scene::Scene& scene, fungl::scene::NodeId parent, fungl::Bounds bounds, std::string_view text,
                                   fungl::Color color, bool active = false) -> std::expected<void, fungl::Error>;
        [[nodiscard]] auto arrange(fungl::scene::Scene& scene, fungl::scene::NodeId parent, fungl::Bounds bounds, std::string_view text,
                                   fungl::Color color, bool active, State state) -> std::expected<void, fungl::Error>;
        [[nodiscard]] auto node() const -> fungl::scene::NodeId;

    private:
        fungl::scene::NodeId node_;
        fungl::Size size_;
        std::string text_;
        fungl::Color color_;
        bool active_{};
        State state_;
        fungl::Point position_;
    };
}
