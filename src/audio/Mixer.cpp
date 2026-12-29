module fungl.audio;

import std;
import fungl;

namespace fungl::audio
{
    namespace
    {
        [[nodiscard]] auto ValidVolume(float volume) noexcept -> bool
        {
            return volume >= 0 && volume <= 1;
        }

        [[nodiscard]] auto InvalidVolume() -> std::unexpected<Error>
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "Volume must be between 0 and 1"}};
        }
    }

    struct Playback::Voice
    {
        Sound sound;
        std::size_t offset{};
        // Only the mixer advances the cursor. Handles can change these between blocks.
        std::atomic<float> volume;
        std::atomic<bool> active{true};

        Voice(Sound effect, float gain) : sound{std::move(effect)}, volume{gain}
        {
        }
    };

    auto Playback::playing() const noexcept -> bool
    {
        const auto voice = voice_.lock();
        return voice && voice->active.load();
    }

    auto Playback::setVolume(float volume) const -> std::expected<void, Error>
    {
        if (!ValidVolume(volume))
        {
            return InvalidVolume();
        }

        const auto voice = voice_.lock();

        if (!voice || !voice->active.load())
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "Playback has ended"}};
        }

        voice->volume.store(volume);
        return {};
    }

    auto Playback::stop() const noexcept -> void
    {
        if (const auto voice = voice_.lock())
        {
            voice->active.store(false);
        }
    }

    auto Mixer::play(const Sound& sound, float volume) -> std::expected<Playback, Error>
    {
        if (std::empty(sound.samples()))
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "Cannot play an empty sound"}};
        }

        if (!ValidVolume(volume))
        {
            return InvalidVolume();
        }

        // Reclaim finished effects on the calling thread, outside the audio callback.
        std::erase_if(voices_, [](const auto& voice) { return !voice->active.load(); });
        return Playback{voices_.emplace_back(std::make_shared<Playback::Voice>(sound, volume))};
    }

    auto Mixer::stopAll() noexcept -> void
    {
        voices_.clear();
    }

    auto Mixer::mix(std::span<std::array<float, 2>> frames) noexcept -> void
    {
        std::ranges::fill(frames, std::array<float, 2>{});

        for (const auto& voice : voices_)
        {
            if (!voice->active.load())
            {
                continue;
            }

            const float volume = voice->volume.load();
            const auto samples = voice->sound.samples();
            const auto count = std::min(std::size(frames), (std::size(samples) - voice->offset) / 2);

            for (auto& frame : frames.first(count))
            {
                frame[0] += samples[voice->offset++] * volume;
                frame[1] += samples[voice->offset++] * volume;
            }

            if (voice->offset == std::size(samples))
            {
                voice->active.store(false);
            }
        }

        for (auto& frame : frames)
        {
            for (auto& sample : frame)
            {
                sample = std::clamp(sample, -1.0F, 1.0F);
            }
        }
    }
}
