module fungl.audio;

import std;
import fungl;
import :music_stream;

extern "C++" namespace fungl::audio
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

        enum class Status : std::uint8_t
        {
            Playing,
            Paused,
            Ended
        };
    }

    struct Playback::Voice
    {
        std::atomic<float> volume;
        std::atomic<Status> status{Status::Playing};

        explicit Voice(float gain) noexcept : volume{gain}
        {
        }
    };

    struct Mixer::Effect final : Playback::Voice
    {
        Sound sound;
        std::size_t offset{};

        Effect(Sound effect, float gain) : Voice{gain}, sound{std::move(effect)}
        {
        }
    };

    struct Mixer::Music final : Playback::Voice
    {
        // Expired Playback handles keep the control block, never the sample queue.
        std::unique_ptr<detail::MusicStream> stream{std::make_unique<detail::MusicStream>()};

        explicit Music(float gain) : Voice{gain}
        {
        }
    };

    auto Playback::playing() const noexcept -> bool
    {
        const auto voice = voice_.lock();
        return voice && voice->status.load() == Status::Playing;
    }

    auto Playback::paused() const noexcept -> bool
    {
        const auto voice = voice_.lock();
        return voice && voice->status.load() == Status::Paused;
    }

    auto Playback::pause() const noexcept -> void
    {
        if (const auto voice = voice_.lock())
        {
            auto expected = Status::Playing;
            std::ignore = voice->status.compare_exchange_strong(expected, Status::Paused);
        }
    }

    auto Playback::resume() const noexcept -> void
    {
        if (const auto voice = voice_.lock())
        {
            // A stop or natural end always wins a race with resume.
            auto expected = Status::Paused;
            std::ignore = voice->status.compare_exchange_strong(expected, Status::Playing);
        }
    }

    auto Playback::setVolume(float volume) const -> std::expected<void, Error>
    {
        if (!ValidVolume(volume))
        {
            return InvalidVolume();
        }

        const auto voice = voice_.lock();

        if (!voice || voice->status.load() == Status::Ended)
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
            voice->status.store(Status::Ended);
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
        std::erase_if(effects_, [](const auto& effect) { return effect->status.load() == Status::Ended; });
        return Playback{effects_.emplace_back(std::make_shared<Effect>(sound, volume))};
    }

    auto Mixer::prepareMusic(const std::filesystem::path& path, MusicOptions options) -> std::expected<std::shared_ptr<Music>, Error>
    {
        if (!ValidVolume(options.volume))
        {
            return InvalidVolume();
        }

        auto prepared = std::make_shared<Music>(options.volume);

        if (auto opened = prepared->stream->open(path, options.loop); !opened)
        {
            return std::unexpected{std::move(opened.error())};
        }

        return prepared;
    }

    auto Mixer::startMusic(std::shared_ptr<Music> & prepared) noexcept -> Playback
    {
        // The caller releases the previous decoder after unlocking the device.
        music_.swap(prepared);

        if (prepared)
        {
            prepared->status.store(Status::Ended);
        }

        return Playback{music_};
    }

    auto Mixer::playMusic(const std::filesystem::path& path, MusicOptions options) -> std::expected<Playback, Error>
    {
        auto prepared = prepareMusic(path, options);

        if (!prepared)
        {
            return std::unexpected{std::move(prepared.error())};
        }

        return startMusic(*prepared);
    }

    auto Mixer::updateMusic() -> std::expected<void, Error>
    {
        if (!music_)
        {
            return {};
        }

        if (music_->status.load() == Status::Ended)
        {
            music_->stream->close();
            return {};
        }

        auto result = music_->stream->refill();

        if (!result)
        {
            music_->status.store(Status::Ended);
            music_->stream->close();
        }

        return result;
    }

    auto Mixer::setMusicVolume(float volume) -> std::expected<void, Error>
    {
        if (!ValidVolume(volume))
        {
            return InvalidVolume();
        }

        musicVolume_ = volume;
        return {};
    }

    auto Mixer::setEffectsVolume(float volume) -> std::expected<void, Error>
    {
        if (!ValidVolume(volume))
        {
            return InvalidVolume();
        }

        effectsVolume_ = volume;
        return {};
    }

    auto Mixer::stopEffects() noexcept -> void
    {
        effects_.clear();
    }

    auto Mixer::stopAll() noexcept -> void
    {
        stopEffects();
        music_.reset();
    }

    // Only mark voices in the callback. File handles belong to the application thread.
    auto Mixer::endPlayback() noexcept -> void
    {
        for (const auto& effect : effects_)
        {
            effect->status.store(Status::Ended);
        }

        if (music_)
        {
            music_->status.store(Status::Ended);
        }
    }

    auto Mixer::mix(std::span<std::array<float, 2>> frames) noexcept -> void
    {
        std::ranges::fill(frames, std::array<float, 2>{});

        if (music_ && music_->status.load() == Status::Playing)
        {
            if (music_->stream->mix(frames, musicVolume_ * music_->volume.load()))
            {
                music_->status.store(Status::Ended);
            }
        }

        for (const auto& effect : effects_)
        {
            if (effect->status.load() != Status::Playing)
            {
                continue;
            }

            const float volume = effectsVolume_ * effect->volume.load();
            const auto samples = effect->sound.samples();
            const auto count = std::min(std::size(frames), (std::size(samples) - effect->offset) / 2);

            for (auto& frame : frames.first(count))
            {
                frame[0] += samples[effect->offset++] * volume;
                frame[1] += samples[effect->offset++] * volume;
            }

            if (effect->offset == std::size(samples))
            {
                effect->status.store(Status::Ended);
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
