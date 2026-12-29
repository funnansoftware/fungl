export module fungl.audio:playback;

import std;
import fungl;

export namespace fungl::audio
{
    // A handle controls one play. Dropping it lets the effect finish.
    class Playback
    {
    public:
        [[nodiscard]] auto playing() const noexcept -> bool;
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
