export module fungl:sprite_animation;

import std;
import :animation_mode;
import :error;
import :sprite_frame;
import :texture_rect;

export namespace fungl
{
    // Playback owns the sequence. The sprite keeps its texture and drawing options.
    class SpriteAnimation
    {
    public:
        [[nodiscard]] static auto create(std::span<const SpriteFrame> frames, AnimationMode mode = AnimationMode::Loop)
            -> std::expected<SpriteAnimation, Error>;

        [[nodiscard]] auto source() const noexcept -> TextureRect;
        [[nodiscard]] auto frameIndex() const noexcept -> std::size_t;
        auto advance(std::chrono::nanoseconds elapsed) noexcept -> void;

        [[nodiscard]] auto getSpeed() const noexcept -> float;
        [[nodiscard]] auto setSpeed(float speed) -> std::expected<void, Error>;
        auto pause() noexcept -> void;
        auto resume() noexcept -> void;
        [[nodiscard]] auto paused() const noexcept -> bool;

        // Once holds the last frame after its full duration. Restart plays from frame zero at the current speed.
        [[nodiscard]] auto finished() const noexcept -> bool;
        auto restart() noexcept -> void;

    private:
        struct Frame
        {
            TextureRect source{};
            std::chrono::nanoseconds end{};
        };

        explicit SpriteAnimation(AnimationMode mode) noexcept;

        std::vector<Frame> frames_;
        AnimationMode mode_;
        std::chrono::nanoseconds position_{};
        double fraction_{};
        float speed_{1.0F};
        bool paused_{};
    };
}
