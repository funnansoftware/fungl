export module fungl.audio:audio_device;

import std;
import fungl;
import :playback;
import :sound;

export namespace fungl::audio
{
    class AudioDevice
    {
    public:
        [[nodiscard]] static auto create() -> std::expected<AudioDevice, Error>;

        ~AudioDevice();
        AudioDevice(const AudioDevice&) = delete;
        AudioDevice(AudioDevice&&) noexcept;
        auto operator=(const AudioDevice&) -> AudioDevice& = delete;
        auto operator=(AudioDevice&&) noexcept -> AudioDevice&;

        [[nodiscard]] auto play(const Sound& sound, float volume = 1.0F) -> std::expected<Playback, Error>;
        auto stopAll() -> void;

    private:
        struct State;

        explicit AudioDevice(std::unique_ptr<State> state) noexcept;

        std::unique_ptr<State> state_;
    };
}
