module;

#include <SDL3/SDL.h>

#ifdef __EMSCRIPTEN__
#include <emscripten/em_asm.h>
#endif

module fungl.audio;

import std;
import fungl;

extern "C++" namespace fungl::audio
{
    namespace
    {
        [[nodiscard]] auto CaptureError(std::string_view operation) -> std::unexpected<Error>
        {
            return std::unexpected{Error{.code = ErrorCode::AudioCaptureFailed, .message = std::format("{} failed: {}", operation, SDL_GetError())}};
        }

        // SDL keeps a lost default input open as a silent stand-in. Ask which inputs are really left.
        [[nodiscard]] auto HasInput() noexcept -> bool
        {
            int count{};
            SDL_free(SDL_GetAudioRecordingDevices(&count));
            return count > 0;
        }
    }

    struct RecordingDevice::Session
    {
        bool initialized{};

        Session() = default;
        Session(const Session&) = delete;
        Session(Session&&) = delete;
        auto operator=(const Session&) -> Session& = delete;
        auto operator=(Session&&) -> Session& = delete;

        ~Session()
        {
            if (initialized)
            {
                SDL_QuitSubSystem(SDL_INIT_AUDIO);
            }
        }

        [[nodiscard]] static auto create() -> std::expected<std::shared_ptr<Session>, Error>
        {
            auto session = std::make_shared<Session>();
            session->initialized = SDL_InitSubSystem(SDL_INIT_AUDIO);

            if (!session->initialized)
            {
                return CaptureError("SDL_InitSubSystem");
            }

            return session;
        }
    };

    RecordingDevice::RecordingDevice(std::shared_ptr<Session> session, std::uint32_t id, std::string name)
        : session_{std::move(session)}, id_{id}, name_{std::move(name)}
    {
    }

    auto Microphone::devices() -> std::expected<std::vector<RecordingDevice>, Error>
    {
        auto session = RecordingDevice::Session::create();

        if (!session)
        {
            return std::unexpected{std::move(session.error())};
        }

        int count{};
        const std::unique_ptr<SDL_AudioDeviceID, decltype(&SDL_free)> ids{SDL_GetAudioRecordingDevices(&count), SDL_free};

        if (!ids)
        {
            return CaptureError("SDL_GetAudioRecordingDevices");
        }

        std::vector<RecordingDevice> devices;

        for (const auto id : std::span{ids.get(), static_cast<std::size_t>(count)})
        {
            // A device may disappear between enumeration and the name query.
            if (const auto* name = SDL_GetAudioDeviceName(id))
            {
                devices.push_back(RecordingDevice{*session, id, name});
            }
        }

        return devices;
    }

    struct Microphone::State
    {
        std::shared_ptr<RecordingDevice::Session> session;
        SDL_AudioStream* stream{};
        SDL_AudioDeviceID logical{};
        SDL_AudioDeviceID selected{};
        std::atomic<bool> removed{false};
        std::atomic<bool> inputLost{false};
        bool watching{};
        bool failed{};

        // The stream lock serializes receive and read. Never allocate or call
        // application code from the audio thread, even if the reader falls behind.
        std::array<float, Capacity> samples{};
        std::size_t first{};
        std::size_t count{};
        std::size_t dropped{};

        State() = default;
        State(const State&) = delete;
        State(State&&) = delete;
        auto operator=(const State&) -> State& = delete;
        auto operator=(State&&) -> State& = delete;

        ~State()
        {
            if (watching)
            {
                SDL_RemoveEventWatch(watch, this);
            }

            if (stream != nullptr)
            {
                SDL_DestroyAudioStream(stream);
            }
        }

        // Observe disconnects without consuming events belonging to the host.
        static auto SDLCALL watch(void* userdata, SDL_Event* event) noexcept -> bool
        {
            if (event->type == SDL_EVENT_AUDIO_DEVICE_REMOVED && event->adevice.recording)
            {
                auto& state = *static_cast<State*>(userdata);

                if (event->adevice.which == state.logical || event->adevice.which == state.selected)
                {
                    state.removed.store(true);
                }
                else if (state.selected == SDL_AUDIO_DEVICE_DEFAULT_RECORDING)
                {
                    // SDL reports only the physical device here. It moves the stream to the new default input if
                    // the driver names one. Some drivers, such as ALSA, do not.
                    state.inputLost.store(true);
                }
            }

            return true;
        }

        auto append(std::span<const float> block) noexcept -> void
        {
            for (const auto sample : block)
            {
                // Downmixing and resampling can overshoot the normalized range.
                samples[(first + count) % Capacity] = std::isfinite(sample) ? std::clamp(sample, -1.0F, 1.0F) : 0.0F;

                if (count < Capacity)
                {
                    ++count;
                }
                else
                {
                    first = (first + 1) % Capacity;

                    if (dropped != std::numeric_limits<std::size_t>::max())
                    {
                        ++dropped;
                    }
                }
            }
        }

        static auto SDLCALL receive(void* userdata, SDL_AudioStream* input, int /*additional*/, int /*total*/) noexcept -> void
        {
            auto& state = *static_cast<State*>(userdata);
            constexpr std::size_t blockSize = 512;
            std::array<float, blockSize> block{};

            // SDL's byte estimates can differ from the converted data available.
            for (;;)
            {
                const int bytes = SDL_GetAudioStreamData(input, std::data(block), static_cast<int>(std::span{block}.size_bytes()));

                if (bytes < 0)
                {
                    state.failed = true;
                    std::ignore = SDL_ClearAudioStream(input);
                    return;
                }

                if (bytes == 0)
                {
                    return;
                }

                state.append(std::span{block}.first(static_cast<std::size_t>(bytes) / sizeof(float)));
            }
        }

        auto take(std::span<float> destination) noexcept -> CaptureResult
        {
            const auto length = std::min(count, std::size(destination));

            for (auto& sample : destination.first(length))
            {
                sample = samples[first];
                first = (first + 1) % Capacity;
            }

            count -= length;
            return {.count = length, .dropped = std::exchange(dropped, 0)};
        }
    };

    Microphone::Microphone(std::unique_ptr<State> state) noexcept : state_{std::move(state)}
    {
    }

    Microphone::~Microphone() = default;
    Microphone::Microphone(Microphone&&) noexcept = default;
    auto Microphone::operator=(Microphone&&) noexcept -> Microphone& = default;

    auto Microphone::create() -> std::expected<Microphone, Error>
    {
        auto session = RecordingDevice::Session::create();

        if (!session)
        {
            return std::unexpected{std::move(session.error())};
        }

        if (!HasInput())
        {
            return std::unexpected{Error{.code = ErrorCode::AudioCaptureFailed, .message = "No recording device is connected"}};
        }

        return create(RecordingDevice{std::move(*session), SDL_AUDIO_DEVICE_DEFAULT_RECORDING, {}});
    }

    auto Microphone::create(const RecordingDevice& device) -> std::expected<Microphone, Error>
    {
        if (!device.session_)
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "Invalid recording device"}};
        }

        auto state = std::make_unique<State>();
        state->session = device.session_;
        state->selected = device.id_;
        constexpr SDL_AudioSpec format{.format = SDL_AUDIO_F32, .channels = 1, .freq = SampleRate};
        state->stream = SDL_OpenAudioDeviceStream(device.id_, &format, State::receive, state.get());

        if (state->stream == nullptr)
        {
            return CaptureError("SDL_OpenAudioDeviceStream");
        }

        state->logical = SDL_GetAudioStreamDevice(state->stream);
        state->watching = SDL_AddEventWatch(State::watch, state.get());

        if (!state->watching)
        {
            return CaptureError("SDL_AddEventWatch");
        }

        if (!SDL_ResumeAudioStreamDevice(state->stream))
        {
            return CaptureError("SDL_ResumeAudioStreamDevice");
        }

        return Microphone{std::move(state)};
    }

    auto Microphone::isOpen() const noexcept -> bool
    {
        return state_ != nullptr;
    }

    auto Microphone::read(std::span<float> destination) -> std::expected<CaptureResult, Error>
    {
        if (!state_)
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "Cannot read a closed microphone"}};
        }

#ifdef __EMSCRIPTEN__
        // The browser resolves permission asynchronously, after SDL opens the stream.
        // clang-format off
        if (EM_ASM_INT({
            const recording = Module['SDL3'].audio_recording;
            return recording && recording['funglFailed'] ? 1 : 0;
        }) != 0)
        // clang-format on
        {
            close();
            return std::unexpected{Error{.code = ErrorCode::AudioCaptureFailed, .message = "Microphone access denied or capture ended"}};
        }
#endif

        if (state_->removed.load() || (state_->inputLost.exchange(false) && !HasInput()))
        {
            close();
            return std::unexpected{Error{.code = ErrorCode::AudioCaptureFailed, .message = "Recording device disconnected"}};
        }

        if (!SDL_LockAudioStream(state_->stream))
        {
            return CaptureError("SDL_LockAudioStream");
        }

        const bool failed = state_->failed;
        const auto result = state_->take(destination);
        std::ignore = SDL_UnlockAudioStream(state_->stream);

        if (failed)
        {
            close();
            return std::unexpected{Error{.code = ErrorCode::AudioCaptureFailed, .message = "Failed to convert microphone samples"}};
        }

        return result;
    }

    auto Microphone::close() noexcept -> void
    {
        state_.reset();
    }
}

#ifdef FUNGL_CAPTURE_TESTS
#include "MicrophoneTestAccess.h"

namespace fungl::audio::detail
{
    struct MicrophoneTestAccess
    {
        [[nodiscard]] static auto stream(const Microphone& input) noexcept -> SDL_AudioStream*
        {
            return input.state_->stream;
        }
    };
}

namespace test
{
    extern "C++" auto MicrophoneStream(const fungl::audio::Microphone& input) noexcept -> SDL_AudioStream*
    {
        return fungl::audio::detail::MicrophoneTestAccess::stream(input);
    }
}
#endif
