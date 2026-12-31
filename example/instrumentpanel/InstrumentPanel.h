#pragma once

#include "Flight.h"
#include "PortalDrag.h"

namespace panel
{
    class InstrumentPanel
    {
    public:
        auto advance(float seconds) -> void;
        auto key(fungl::EventKeyboard::Key key) -> void;
        auto press(fungl::Point point, fungl::Size size) -> void;
        auto wheel(fungl::Point point, fungl::Size size, float delta) -> void;
        auto drag(fungl::Point point, fungl::Size size) -> void;
        auto release() -> void;
        auto cancel() -> void;

        [[nodiscard]] auto layout(fungl::Size size) const -> PanelLayout;
        [[nodiscard]] auto focus() const -> Portal;
        [[nodiscard]] auto dropTarget() const -> std::optional<Dock>;
        [[nodiscard]] auto flight() const -> Flight;
        [[nodiscard]] auto paused() const -> bool;
        [[nodiscard]] auto automatic() const -> bool;
        [[nodiscard]] auto range() const -> int;
        [[nodiscard]] auto time() const -> float;
        [[nodiscard]] auto selected() const -> std::optional<std::size_t>;

    private:
        auto pressPortal(fungl::Point point, fungl::Size size, const PanelLayout& view, fungl::Point local) -> void;

        Placements placements_{Tiled};
        Portal focus_{Portal::Flight};
        std::optional<PortalDrag> drag_;
        float time_{};
        bool paused_{};
        bool steering_{};
        std::optional<fungl::Point> attitude_;
        std::size_t rangeIndex_{2};
        std::optional<std::size_t> selected_{0};
    };
}
