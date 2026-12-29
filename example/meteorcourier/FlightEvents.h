#pragma once

// Changes during one simulation step. Several crystals can touch the ship at once.
struct FlightEvents
{
    int pickups{};
    bool hit{};
};
