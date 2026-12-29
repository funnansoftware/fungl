export module fungl.audio:mixer;

import std;
import fungl;
import :audio_device;
import :music_options;
import :playback;
import :sound;

export extern "C++" namespace fungl::audio
{
    // The same stereo mixer can run offline or feed a playback device.
    class Mixer
    {
    public:
        Mixer() = default;
        Mixer(const Mixer&) = delete;
        Mixer(Mixer&&) noexcept = default;
        auto operator=(const Mixer&) -> Mixer& = delete;
        auto operator=(Mixer&&) noexcept -> Mixer& = default;
        ~Mixer() = default;

        [[nodiscard]] auto play(const Sound& sound, float volume = 1.0F) -> std::expected<Playback, Error>;
        [[nodiscard]] auto playMusic(const std::filesystem::path& path, MusicOptions options = {}) -> std::expected<Playback, Error>;
        [[nodiscard]] auto updateMusic() -> std::expected<void, Error>;
        [[nodiscard]] auto setMusicVolume(float volume) -> std::expected<void, Error>;
        [[nodiscard]] auto setEffectsVolume(float volume) -> std::expected<void, Error>;
        auto stopEffects() noexcept -> void;
        auto stopAll() noexcept -> void;
        auto mix(std::span<std::array<float, 2>> frames) noexcept -> void;

    private:
        friend AudioDevice;
        struct Effect;
        struct Music;

        [[nodiscard]] static auto prepareMusic(const std::filesystem::path& path, MusicOptions options)
            -> std::expected<std::shared_ptr<Music>, Error>;
        [[nodiscard]] auto startMusic(std::shared_ptr<Music>& prepared) noexcept -> Playback;
        auto endPlayback() noexcept -> void;

        std::vector<std::shared_ptr<Effect>> effects_;
        std::shared_ptr<Music> music_;
        float musicVolume_{1.0F};
        float effectsVolume_{1.0F};
    };
}
