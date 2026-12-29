module;

#include <SDL3/SDL.h>

module fungl.audio;

import std;
import fungl;

extern "C++" namespace fungl::audio
{
    namespace
    {
        [[nodiscard]] auto AudioError(std::string_view operation) -> std::unexpected<Error>
        {
            return std::unexpected{Error{.code = ErrorCode::AudioPlaybackFailed, .message = std::format("{} failed: {}", operation, SDL_GetError())}};
        }

        // SDL holds the stream lock while requesting audio. Serialize changes to
        // the mixer's voice list with that callback, including on exceptional exits.
        using StreamLock = std::unique_ptr<SDL_AudioStream, decltype(&SDL_UnlockAudioStream)>;

        [[nodiscard]] auto Lock(SDL_AudioStream* stream) -> StreamLock
        {
            return StreamLock{SDL_LockAudioStream(stream) ? stream : nullptr, SDL_UnlockAudioStream};
        }
    }

    struct AudioDevice::State
    {
        Mixer mixer;
        SDL_AudioStream* stream{};
        bool initialized{};
        std::atomic<bool> failed{false};

        State() = default;
        State(const State&) = delete;
        State(State&&) = delete;
        auto operator=(const State&) -> State& = delete;
        auto operator=(State&&) -> State& = delete;

        ~State()
        {
            // Destroying the stream closes the logical device and finishes any
            // outstanding callback before its userdata or mixer can disappear.
            if (stream != nullptr)
            {
                SDL_DestroyAudioStream(stream);
            }

            mixer.stopAll();

            if (initialized)
            {
                SDL_QuitSubSystem(SDL_INIT_AUDIO);
            }
        }

        [[nodiscard]] static auto withMixer(State* state, auto operation) -> decltype(operation(state->mixer))
        {
            if (state == nullptr)
            {
                return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "Cannot use a closed audio device"}};
            }

            const auto lock = Lock(state->stream);

            if (!lock)
            {
                return AudioError("SDL_LockAudioStream");
            }

            if (state->failed.load())
            {
                return std::unexpected{Error{.code = ErrorCode::AudioPlaybackFailed, .message = "Could not queue audio for playback"}};
            }

            return operation(state->mixer);
        }

        static auto SDLCALL supply(void* userdata, SDL_AudioStream* output, int requested, int /*total*/) noexcept -> void
        {
            auto& state = *static_cast<State*>(userdata);
            using Frame = std::array<float, 2>;
            static_assert(sizeof(Frame) == 2 * sizeof(float));
            constexpr int frameBytes = sizeof(Frame);
            constexpr int blockSize = 512;
            std::array<Frame, blockSize> buffer{};

            while (requested > 0 && !state.failed.load())
            {
                const int frames = std::min(blockSize, 1 + ((requested - 1) / frameBytes));
                state.mixer.mix(std::span{buffer}.first(static_cast<std::size_t>(frames)));
                const int bytes = frames * frameBytes;

                if (!SDL_PutAudioStreamData(output, std::data(buffer), bytes))
                {
                    state.mixer.endPlayback();
                    state.failed.store(true);
                    return;
                }

                requested -= bytes;
            }
        }
    };

    AudioDevice::AudioDevice(std::unique_ptr<State> state) noexcept : state_{std::move(state)}
    {
    }

    AudioDevice::~AudioDevice() = default;
    AudioDevice::AudioDevice(AudioDevice&&) noexcept = default;
    auto AudioDevice::operator=(AudioDevice&&) noexcept -> AudioDevice& = default;

    auto AudioDevice::create() -> std::expected<AudioDevice, Error>
    {
        auto state = std::make_unique<State>();

        if (!SDL_InitSubSystem(SDL_INIT_AUDIO))
        {
            return AudioError("SDL_InitSubSystem");
        }

        state->initialized = true;
        constexpr SDL_AudioSpec format{.format = SDL_AUDIO_F32, .channels = 2, .freq = Sound::SampleRate};
        state->stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &format, State::supply, state.get());

        if (state->stream == nullptr)
        {
            return AudioError("SDL_OpenAudioDeviceStream");
        }

        if (!SDL_ResumeAudioStreamDevice(state->stream))
        {
            return AudioError("SDL_ResumeAudioStreamDevice");
        }

        return AudioDevice{std::move(state)};
    }

    auto AudioDevice::play(const Sound& sound, float volume) -> std::expected<Playback, Error>
    {
        return State::withMixer(state_.get(), [&](Mixer& mixer) { return mixer.play(sound, volume); });
    }

    auto AudioDevice::playMusic(const std::filesystem::path& path, MusicOptions options) -> std::expected<Playback, Error>
    {
        if (!state_)
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "Cannot play on a closed device"}};
        }

        // Prefetch before taking SDL's lock so a slow file never stalls effects.
        auto prepared = Mixer::prepareMusic(path, options);

        if (!prepared)
        {
            return std::unexpected{std::move(prepared.error())};
        }

        return State::withMixer(state_.get(), [&](Mixer& mixer) -> std::expected<Playback, Error> { return mixer.startMusic(*prepared); });
    }

    auto AudioDevice::updateMusic() -> std::expected<void, Error>
    {
        if (!state_)
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "Cannot update a closed audio device"}};
        }

        if (state_->failed.load())
        {
            return std::unexpected{Error{.code = ErrorCode::AudioPlaybackFailed, .message = "Could not queue audio for playback"}};
        }

        // The callback only consumes published frames. The application thread
        // owns the decoder and is the only thread that replaces the track.
        return state_->mixer.updateMusic();
    }

    auto AudioDevice::setMusicVolume(float volume) -> std::expected<void, Error>
    {
        return State::withMixer(state_.get(), [volume](Mixer& mixer) { return mixer.setMusicVolume(volume); });
    }

    auto AudioDevice::setEffectsVolume(float volume) -> std::expected<void, Error>
    {
        return State::withMixer(state_.get(), [volume](Mixer& mixer) { return mixer.setEffectsVolume(volume); });
    }

    auto AudioDevice::stopEffects() -> void
    {
        if (state_)
        {
            if (const auto lock = Lock(state_->stream))
            {
                state_->mixer.stopEffects();
            }
        }
    }

    auto AudioDevice::stopAll() -> void
    {
        if (state_)
        {
            // Close the file only after the stream lock has been released.
            std::shared_ptr<Mixer::Music> retired;

            if (const auto lock = Lock(state_->stream))
            {
                retired.swap(state_->mixer.music_);
                state_->mixer.stopEffects();
                std::ignore = SDL_ClearAudioStream(state_->stream);
            }
        }
    }
}
