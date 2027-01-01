#pragma once

#include "Actions.h"
#include "Game.h"

// Bridge per-poll input and per-frame feedback to fixed flight updates.
class Simulation
{
public:
    [[nodiscard]] auto advance(std::chrono::nanoseconds elapsed, const Actions& actions, bool loading = false) -> FlightEvents;
    auto loseFocus() -> void;
    auto suspend() -> void;
    auto resume() -> void;
    [[nodiscard]] auto suspended() const noexcept -> bool;

    [[nodiscard]] auto state() const noexcept -> const Flight&;
    [[nodiscard]] auto renderState() -> const Flight&;
    [[nodiscard]] auto animationTime() const noexcept -> std::chrono::nanoseconds;

private:
    enum class Command : std::uint8_t
    {
        Pause,
        Start
    };

    static constexpr int StepsPerSecond = 120;
    static constexpr int MaxSteps = 6;
    fungl::FixedStepClock clock_{StepsPerSecond, MaxSteps};
    Game game_;
    std::vector<Command> pending_;
    std::int64_t steps_{};
    double interpolation_{};
    fungl::Point previousShip_{};
    float previousBank_{};
    Flight rendered_;
    bool suspended_{};
    bool resetElapsed_{};

    auto applyCommands(const Actions& actions, bool stepping) -> void;
};
