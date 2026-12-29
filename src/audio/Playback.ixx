export module fungl.audio:playback;

import std;
import fungl;

export extern "C++" namespace fungl::audio
{
    // Copies control one effect or music track. Dropping them leaves it playing.
    class Playback
    {
    public:
        [[nodiscard]] auto playing() const noexcept -> bool;
        [[nodiscard]] auto paused() const noexcept -> bool;
        auto pause() const noexcept -> void;
        auto resume() const noexcept -> void;
        [[nodiscard]] auto setVolume(float volume) const -> std::expected<void, Error>;
        auto stop() const noexcept -> void;

    private:
        friend class Mixer;
        struct Voice;

        explicit Playback(const std::shared_ptr<Voice>& voice) noexcept : voice_{voice}
        {
        }

        std::weak_ptr<Voice> voice_;
    };
}
