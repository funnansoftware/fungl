#pragma once

import std;
import fungl;

class Controls
{
public:
    auto handle(const fungl::EventGamepad& event, const fungl::InputState& input) -> void;
    auto reset() -> void;

    // Keep gamepad requests even if another controller takes over this frame.
    [[nodiscard]] auto takeStart() -> bool;
    [[nodiscard]] auto takePause() -> bool;
    [[nodiscard]] auto direction(const fungl::InputState& input) const -> fungl::Point;

private:
    bool start_{};
    bool pause_{};
    std::optional<std::uint32_t> device_;
};
