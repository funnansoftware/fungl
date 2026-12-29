#pragma once

import std;
import fungl;

#include "Actions.h"
#include "Bindings.h"

class Controls
{
public:
    [[nodiscard]] auto getBindings() const -> const Bindings&;
    auto setBindings(Bindings bindings) -> void;

    // Observe gamepad events in order, then read all actions once after polling.
    auto handle(const fungl::EventGamepad& event, const fungl::InputState& input) -> void;
    auto reset() -> void;
    [[nodiscard]] auto read(const fungl::InputState& input) const -> Actions;

private:
    [[nodiscard]] auto direction(const fungl::InputState& input) const -> fungl::Point;

    Bindings bindings_;
    std::optional<std::uint32_t> device_;
};
