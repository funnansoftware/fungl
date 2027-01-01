export module fungl.ui:reply;

import std;
import :control_id;

import fungl.scene;
import :control_hit;
import :action;
import :tab_exit;

export extern "C++" namespace fungl::ui
{
    struct Reply
    {
        bool handled{};
        std::optional<Action> action = std::nullopt;
        std::optional<ControlHit> controlHit = std::nullopt;
        std::optional<scene::Pick> hit = std::nullopt;
        TabExit tabExit{TabExit::None};

        [[nodiscard]] auto activated() const noexcept -> std::optional<ControlId>;
        [[nodiscard]] auto activated(ControlId id) const noexcept -> bool;
        [[nodiscard]] auto toggled(ControlId id) const noexcept -> std::optional<bool>;
        [[nodiscard]] auto chosen(ControlId id) const noexcept -> std::optional<std::size_t>;
    };
}
