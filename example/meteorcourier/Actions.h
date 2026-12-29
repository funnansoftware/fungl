#pragma once

import fungl;

// A snapshot for one poll. Steering is continuous, commands last one frame.
struct Actions
{
    fungl::Point move{};
    bool start{};
    bool pause{};
    bool musicVolume{};
    bool effectsVolume{};
    bool loadShip{};
    bool chooseMusic{};
};
