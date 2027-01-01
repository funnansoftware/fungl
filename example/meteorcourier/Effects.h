#pragma once

import std;
import fungl;
import fungl.audio;

#include "Flight.h"
#include "FlightEvents.h"

struct Actions;

struct Effects
{
    fungl::audio::AudioDevice device;
    fungl::audio::Sound pickup;
    fungl::audio::Sound impact;
    std::optional<fungl::audio::Playback> music;
    static constexpr int FullVolume = 100;
    int musicPercent{FullVolume};
    int effectsPercent{FullVolume};
    bool musicFailed{};

    [[nodiscard]] static auto create() -> std::expected<Effects, fungl::Error>;
    auto suspend() -> void;
    auto transition(Flight::Phase before, Flight::Phase after, const std::filesystem::path& track) -> void;
    auto update(const Actions& actions) -> void;
    auto play(FlightEvents events) -> void;
    [[nodiscard]] auto status() const -> std::string;
};
