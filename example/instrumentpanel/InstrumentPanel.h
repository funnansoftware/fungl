#pragma once

#include "Dashboard.h"
#include "Flight.h"
#include "LayoutSettings.h"
#include "PortalDrag.h"

namespace panel
{
    class InstrumentPanel
    {
    public:
        InstrumentPanel() = default;
        explicit InstrumentPanel(LayoutSettings settings, const fungl::Font* font = nullptr);

        [[nodiscard]] auto draw(fungl::RenderTarget& target, fungl::Size size, float density) -> std::expected<void, fungl::Error>;

        auto advance(float seconds) -> void;
        auto key(fungl::EventKeyboard::Key key) -> void;
        [[nodiscard]] auto focus(FocusMove move, fungl::Size size) -> std::expected<void, fungl::Error>;
        auto pressFocused() -> void;
        [[nodiscard]] auto press(fungl::Point point, fungl::Size size) -> std::expected<void, fungl::Error>;
        [[nodiscard]] auto move(fungl::Point point, fungl::Size size, bool mouse) -> std::expected<void, fungl::Error>;
        auto leave() -> void;
        [[nodiscard]] auto wheel(fungl::Point point, fungl::Size size, float delta) -> std::expected<void, fungl::Error>;
        auto drag(fungl::Point point, fungl::Size size) -> void;
        auto release() -> void;
        auto cancel() -> void;

        [[nodiscard]] auto layout(fungl::Size size) const -> PanelLayout;
        [[nodiscard]] auto settings() const -> const LayoutSettings&;
        [[nodiscard]] auto front() const -> Portal;
        [[nodiscard]] auto focused() const -> PanelControl;
        [[nodiscard]] auto state(PanelControl control) const -> PanelButton::State;
        [[nodiscard]] auto dropTarget() const -> std::optional<Dock>;
        [[nodiscard]] auto flight() const -> Flight;
        [[nodiscard]] auto paused() const -> bool;
        [[nodiscard]] auto automatic() const -> bool;
        [[nodiscard]] auto range() const -> int;
        [[nodiscard]] auto time() const -> float;
        [[nodiscard]] auto selected() const -> std::optional<std::size_t>;

    private:
        auto activate(PanelControl control) -> void;
        auto pressPortal(Portal portal, fungl::Point local, fungl::Size size, fungl::Point point) -> void;

        Dashboard dashboard_;
        LayoutSettings settings_;
        PanelControl focused_{PanelControl::None};
        PanelControl hovered_{PanelControl::None};
        PanelControl pressed_{PanelControl::None};
        bool inside_{};
        std::optional<PortalDrag> drag_;
        float time_{};
        bool paused_{};
        bool steering_{};
        std::optional<fungl::Point> attitude_;
        std::size_t rangeIndex_{2};
        std::optional<std::size_t> selected_{0};
    };
}
