module;

#include <SDL3/SDL.h>

module fungl.audio;

import std;
import fungl;

namespace fungl::audio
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
        bool failed{};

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

            if (initialized)
            {
                SDL_QuitSubSystem(SDL_INIT_AUDIO);
            }
        }

        static auto SDLCALL supply(void* userdata, SDL_AudioStream* output, int requested, int /*total*/) noexcept -> void
        {
            auto& state = *static_cast<State*>(userdata);
            using Frame = std::array<float, 2>;
            static_assert(sizeof(Frame) == 2 * sizeof(float));
            constexpr int frameBytes = sizeof(Frame);
            constexpr int blockSize = 512;
            std::array<Frame, blockSize> buffer{};

            while (requested > 0 && !state.failed)
            {
                const int frames = std::min(blockSize, 1 + ((requested - 1) / frameBytes));
                state.mixer.mix(std::span{buffer}.first(static_cast<std::size_t>(frames)));
                const int bytes = frames * frameBytes;

                if (!SDL_PutAudioStreamData(output, std::data(buffer), bytes))
                {
                    state.failed = true;
                    state.mixer.stopAll();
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
        if (!state_)
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "Cannot play on a closed device"}};
        }

        const auto lock = Lock(state_->stream);

        if (!lock)
        {
            return AudioError("SDL_LockAudioStream");
        }

        if (state_->failed)
        {
            return std::unexpected{Error{.code = ErrorCode::AudioPlaybackFailed, .message = "Could not queue audio for playback"}};
        }

        return state_->mixer.play(sound, volume);
    }

    auto AudioDevice::stopAll() -> void
    {
        if (state_)
        {
            if (const auto lock = Lock(state_->stream))
            {
                state_->mixer.stopAll();
                std::ignore = SDL_ClearAudioStream(state_->stream);
            }
        }
    }
}
