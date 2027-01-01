#pragma once

#include "Dashboard.h"
#include "Flight.h"
#include "LayoutSettings.h"
#include "PanelInput.h"

namespace panel
{
    class InstrumentPanel
    {
    public:
        struct State
        {
            bool hovered{};
            bool pressed{};
            bool focused{};

            constexpr auto operator==(const State&) const noexcept -> bool = default;
        };

        InstrumentPanel() = default;
        explicit InstrumentPanel(LayoutSettings settings, const fungl::Font* font = nullptr);

        [[nodiscard]] auto draw(fungl::RenderTarget& target, fungl::Size size, float density) -> std::expected<void, fungl::Error>;
        [[nodiscard]] auto input(const fungl::Event& event, fungl::Size size, fungl::ui::TabExit* exit = nullptr)
            -> std::expected<void, fungl::Error>;
        [[nodiscard]] auto controls() -> fungl::ui::Controls&;
        [[nodiscard]] auto apply(const fungl::ui::Reply& reply, fungl::Size size) -> std::expected<void, fungl::Error>;

        auto advance(float seconds) -> void;
        auto key(fungl::EventKeyboard::Key key) -> void;

        [[nodiscard]] auto layout(fungl::Size size) const -> PanelLayout;
        [[nodiscard]] auto settings() const -> const LayoutSettings&;
        [[nodiscard]] auto front() const -> Portal;
        [[nodiscard]] auto focused() const -> PanelControl;
        [[nodiscard]] auto state(PanelControl control) const -> State;
        [[nodiscard]] auto dropTarget() const -> std::optional<Dock>;
        [[nodiscard]] auto flight() const -> Flight;
        [[nodiscard]] auto paused() const -> bool;
        [[nodiscard]] auto automatic() const -> bool;
        [[nodiscard]] auto range() const -> int;
        [[nodiscard]] auto rangeIndex() const -> std::size_t;
        [[nodiscard]] auto time() const -> float;
        [[nodiscard]] auto selected() const -> std::optional<std::size_t>;

    private:
        auto apply(const fungl::ui::Reply& reply) -> void;
        auto pressPortal(PanelInput::Pointer source, const fungl::scene::Pick& hit, fungl::Size size, fungl::Point point) -> void;
        [[nodiscard]] auto handlePortal(const fungl::Event& event, const fungl::scene::Pick& hit, fungl::Size size) -> bool;
        auto drag(PanelInput& gesture, fungl::Point point, fungl::Size size) -> void;
        auto release() -> void;
        auto cancel() -> void;
        auto handleGesture(PanelInput& gesture, const fungl::Event& event, fungl::Size size) -> void;

        Dashboard dashboard_;
        LayoutSettings settings_;
        std::optional<PanelInput> gesture_;
        float time_{};
        bool paused_{};
        std::optional<fungl::Point> attitude_;
        std::size_t rangeIndex_{2};
        std::optional<std::size_t> selected_{0};
    };
}
