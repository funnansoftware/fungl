export module fungl.audio:audio_device;

import std;
import fungl;
import :music_options;
import :playback;
import :sound;

export extern "C++" namespace fungl::audio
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
        [[nodiscard]] auto playMusic(const std::filesystem::path& path, MusicOptions options = {}) -> std::expected<Playback, Error>;
        // Refill the current track on the application thread, typically once per frame.
        [[nodiscard]] auto updateMusic() -> std::expected<void, Error>;
        [[nodiscard]] auto setMusicVolume(float volume) -> std::expected<void, Error>;
        [[nodiscard]] auto setEffectsVolume(float volume) -> std::expected<void, Error>;
        auto stopEffects() -> void;
        auto stopAll() -> void;

    private:
        struct State;

        explicit AudioDevice(std::unique_ptr<State> state) noexcept;

        std::unique_ptr<State> state_;
    };
}
