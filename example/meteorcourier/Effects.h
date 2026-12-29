#pragma once

import std;
import fungl;
import fungl.audio;

#include "FlightEvents.h"

struct Effects
{
    fungl::audio::AudioDevice device;
    fungl::audio::Sound pickup;
    fungl::audio::Sound impact;

    [[nodiscard]] static auto create() -> std::expected<Effects, fungl::Error>;
    auto play(FlightEvents events) -> void;
};
