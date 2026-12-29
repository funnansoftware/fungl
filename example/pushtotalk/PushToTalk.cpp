#include "PushToTalk.h"

namespace
{
    using fungl::audio::Microphone;
    constexpr int Rate = Microphone::SampleRate;

    // A brief tone lets the user check output even while the microphone is open.
    [[nodiscard]] auto TestTone() -> std::vector<float>
    {
        constexpr float frequency = 660;
        constexpr float volume = 0.12F;
        constexpr int length = Rate / 5;
        constexpr float phase = 2 * std::numbers::pi_v<float> * frequency / Rate;
        std::vector<float> samples(length);

        for (auto&& [index, sample] : std::views::zip(std::views::iota(0), samples))
        {
            const auto position = static_cast<float>(index);
            const float envelope = std::sin(std::numbers::pi_v<float> * position / length);
            sample = volume * envelope * std::sin(phase * position);
        }

        return samples;
    }
}

auto PushToTalk::handleEvent(const fungl::EventKeyboard& event) -> void
{
    using Key = fungl::EventKeyboard::Key;

    if (!focused_ || event.repeat)
    {
        return;
    }

    if (event.type == fungl::EventKeyboard::Type::Released)
    {
        if (event.key == Key::Space)
        {
            release();
        }

        return;
    }

    switch (event.key)
    {
        case Key::Space:
            start();
            break;
        case Key::T:
            std::ignore = play(TestTone());
            break;
        case Key::Escape:
            cancel();
            break;
        default:
            break;
    }
}

auto PushToTalk::handleEvent(const fungl::EventWindow& event) -> void
{
    using Type = fungl::EventWindow::Type;

    if (event.type == Type::LostFocus || event.type == Type::Closed)
    {
        focused_ = false;
        cancel();
    }
    else if (event.type == Type::Focused)
    {
        focused_ = true;
    }
}

auto PushToTalk::start() -> void
{
    if (microphone_ || count_ != 0)
    {
        return;
    }

    if (replay_)
    {
        replay_->stop();
    }

    // Only an explicit press can request recording permission.
    auto opened = Microphone::create();

    if (!opened)
    {
        std::cerr << opened.error().message << '\n';
        notice_ = "MIC UNAVAILABLE";
        return;
    }

    microphone_ = std::move(*opened);
    deadline_ = Clock::now() + std::chrono::seconds{MaxSeconds};
    message_.resize(static_cast<std::size_t>(MaxSeconds) * Rate);
    notice_ = "HOLD SPACE TO RECORD";
}

auto PushToTalk::update() -> void
{
    if (!microphone_)
    {
        return;
    }

    const auto remaining = std::span{message_}.subspan(count_);
    const auto block = microphone_->read(remaining);

    if (!block || block->dropped != 0)
    {
        std::cerr << (block ? "Microphone buffer overflow" : block.error().message) << '\n';
        microphone_.reset();
        count_ = 0;
        peak_ = 0;
        notice_ = "RECORDING INTERRUPTED";
        return;
    }

    constexpr float decay = 0.9F;
    peak_ *= decay;

    for (const float sample : remaining.first(block->count))
    {
        peak_ = std::max(peak_, std::abs(sample));
    }

    count_ += block->count;

    // Bound both memory and open time, even when a device delivers no samples.
    if (count_ == std::size(message_) || Clock::now() >= deadline_)
    {
        microphone_.reset();
        peak_ = 0;
        notice_ = count_ == 0 ? "NO INPUT" : "RELEASE TO PLAY";
    }
}

auto PushToTalk::release() -> void
{
    // Drain the tail before closing. Never feed live input to the speakers.
    update();

    if (microphone_ && count_ == 0)
    {
        notice_ = "NO INPUT";
    }

    microphone_.reset();
    peak_ = 0;

    if (count_ != 0)
    {
        notice_ = "HOLD SPACE TO RECORD";
        replay_ = play(std::span{message_}.first(count_));
        count_ = 0;
    }
}

auto PushToTalk::cancel() -> void
{
    microphone_.reset();
    count_ = 0;
    peak_ = 0;
    notice_ = "HOLD SPACE TO RECORD";

    if (speaker_)
    {
        speaker_->stopAll();
    }
}

auto PushToTalk::play(std::span<const float> samples) -> std::optional<fungl::audio::Playback>
{
    if (!speaker_)
    {
        auto opened = fungl::audio::AudioDevice::create();

        if (!opened)
        {
            std::cerr << opened.error().message << '\n';
            notice_ = "OUTPUT UNAVAILABLE";
            return {};
        }

        speaker_ = std::move(*opened);
    }

    auto played = fungl::audio::Sound::fromSamples(samples, Rate).and_then([this](const auto& sound) { return speaker_->play(sound); });

    if (!played)
    {
        std::cerr << played.error().message << '\n';
        notice_ = "PLAYBACK FAILED";
        return {};
    }

    return *played;
}

auto PushToTalk::recording() const -> bool
{
    return microphone_.has_value();
}

auto PushToTalk::playing() const -> bool
{
    return replay_ && replay_->playing();
}

auto PushToTalk::level() const -> float
{
    return peak_;
}

auto PushToTalk::seconds() const -> float
{
    return static_cast<float>(count_) / Rate;
}

auto PushToTalk::status() const -> std::string_view
{
    if (recording())
    {
        return count_ == 0 ? "WAITING FOR INPUT" : "RECORDING";
    }

    return playing() ? "PLAYING BACK" : notice_;
}
