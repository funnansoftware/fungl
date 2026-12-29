export module fungl.audio:mixer;

import std;
import fungl;
import :playback;
import :sound;

export namespace fungl::audio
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
        auto stopAll() noexcept -> void;
        auto mix(std::span<std::array<float, 2>> frames) noexcept -> void;

    private:
        std::vector<std::shared_ptr<Playback::Voice>> voices_;
    };
}
