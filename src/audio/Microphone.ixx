export module fungl.audio:microphone;

import std;
import fungl;
import :capture_result;
import :recording_device;

namespace fungl::audio::detail
{
    struct MicrophoneTestAccess;
}

export extern "C++" namespace fungl::audio
{
    class Microphone
    {
    public:
        static constexpr int SampleRate = 48000;
        static constexpr std::size_t Capacity = SampleRate / 2;

        [[nodiscard]] static auto devices() -> std::expected<std::vector<RecordingDevice>, Error>;
        // Both factories start capture. Call only after the user opts in.
        [[nodiscard]] static auto create() -> std::expected<Microphone, Error>;
        [[nodiscard]] static auto create(const RecordingDevice& device) -> std::expected<Microphone, Error>;

        ~Microphone();
        Microphone(const Microphone&) = delete;
        Microphone(Microphone&&) noexcept;
        auto operator=(const Microphone&) -> Microphone& = delete;
        auto operator=(Microphone&&) noexcept -> Microphone&;

        [[nodiscard]] auto isOpen() const noexcept -> bool;
        // Read available mono samples without waiting for the buffer to fill.
        [[nodiscard]] auto read(std::span<float> destination) -> std::expected<CaptureResult, Error>;
        auto close() noexcept -> void;

    private:
        friend struct detail::MicrophoneTestAccess;
        struct State;

        explicit Microphone(std::unique_ptr<State> state) noexcept;

        std::unique_ptr<State> state_;
    };
}
