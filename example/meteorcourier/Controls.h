#pragma once

import std;
import fungl;

#include "Actions.h"
#include "Bindings.h"
#include "FlightEvents.h"

class Controls
{
public:
    [[nodiscard]] auto getBindings() const -> const Bindings&;
    auto setBindings(Bindings bindings) -> void;

    // Observe gamepad events in order, then read all actions once after polling.
    auto handle(const fungl::EventGamepad& event, const fungl::InputState& input) -> void;
    auto drop(const fungl::EventDrop& event) -> void;
    [[nodiscard]] auto takeShip() -> std::optional<std::filesystem::path>;
    auto loseFocus() -> void;
    auto gainFocus(const fungl::InputState& input) -> void;
    [[nodiscard]] auto read(const fungl::InputState& input) const -> Actions;
    [[nodiscard]] auto rumbleTarget(FlightEvents events) const -> std::optional<std::uint32_t>;

private:
    [[nodiscard]] auto steers(Bindings::Button button) const -> bool;
    [[nodiscard]] auto direction(const fungl::InputState& input) const -> fungl::Point;

    std::optional<std::filesystem::path> candidate_;
    std::optional<std::filesystem::path> ship_;
    Bindings bindings_;
    std::optional<std::uint32_t> device_;
    bool focused_{true};
};
