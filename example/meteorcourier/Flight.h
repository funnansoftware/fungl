#pragma once

import std;
import fungl;

#include "Body.h"

// The view only needs the current state of the flight.
struct Flight
{
    enum class Phase : std::uint8_t
    {
        Ready,
        Flying,
        Paused,
        Delivered,
        Wrecked
    };

    Phase phase{Phase::Ready};
    fungl::Point ship{};
    float bank{};
    int hull{3};
    int cargo{};
    float elapsed{};
    float shield{};
    float flash{};
    std::vector<Body> bodies;
};
