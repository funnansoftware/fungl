#pragma once

import std;
import fungl;

#include "Flight.h"
#include "FlightEvents.h"

// Keep movement and collisions in a fixed playfield, independent of the window size.
class Game
{
public:
    static constexpr fungl::Size Playfield{.width = 1280, .height = 720};
    static constexpr float Width = static_cast<float>(Playfield.width);
    static constexpr float Height = static_cast<float>(Playfield.height);
    static constexpr fungl::Point Gate{.x = Width / 2, .y = 160};
    static constexpr int Capacity = 5;

    Game();
    [[nodiscard]] auto state() const noexcept -> const Flight&;
    auto start() -> void;
    auto pause() -> void;
    [[nodiscard]] auto update(float seconds, fungl::Point direction) -> FlightEvents;

private:
    Flight flight_;
    std::minstd_rand random_;
    float nextMeteor_{};
    float nextCrystal_{};

    auto spawn(float seconds) -> void;
    [[nodiscard]] auto remove(const Body& body) -> bool;
};
