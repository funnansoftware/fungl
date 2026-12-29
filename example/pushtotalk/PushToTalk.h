#pragma once

import std;
import fungl;
import fungl.audio;

class PushToTalk
{
public:
    static constexpr int MaxSeconds = 5;

    auto handleEvent(const fungl::EventKeyboard& event) -> void;
    auto handleEvent(const fungl::EventWindow& event) -> void;
    auto update() -> void;

    [[nodiscard]] auto recording() const -> bool;
    [[nodiscard]] auto playing() const -> bool;
    [[nodiscard]] auto level() const -> float;
    [[nodiscard]] auto seconds() const -> float;
    [[nodiscard]] auto status() const -> std::string_view;

private:
    using Clock = std::chrono::steady_clock;

    auto start() -> void;
    auto release() -> void;
    auto cancel() -> void;
    [[nodiscard]] auto play(std::span<const float> samples) -> std::optional<fungl::audio::Playback>;

    std::optional<fungl::audio::Microphone> microphone_;
    std::optional<fungl::audio::AudioDevice> speaker_;
    std::optional<fungl::audio::Playback> replay_;
    std::vector<float> message_;
    Clock::time_point deadline_;
    std::size_t count_{};
    float peak_{};
    bool focused_{true};
    std::string_view notice_{"HOLD SPACE TO RECORD"};
};
