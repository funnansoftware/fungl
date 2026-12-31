#pragma once

#include "Flight.h"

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

        [[nodiscard]] auto flight() const -> Flight;
        [[nodiscard]] auto paused() const -> bool;
        [[nodiscard]] auto automatic() const -> bool;
        [[nodiscard]] auto range() const -> int;
        [[nodiscard]] auto time() const -> float;
        [[nodiscard]] auto selected() const -> std::optional<std::size_t>;

    private:
        float time_{};
        bool paused_{};
        bool dragging_{};
        std::optional<fungl::Point> attitude_;
        std::size_t rangeIndex_{2};
        std::optional<std::size_t> selected_{0};
    };
}
