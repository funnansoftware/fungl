module fungl;

import std;
import :animation_mode;
import :error;
import :sprite_animation;
import :sprite_frame;
import :texture_rect;

namespace fungl
{
    using std::chrono::nanoseconds;

    namespace
    {
        // Subtract before adding so a long update cannot overflow the playhead.
        [[nodiscard]] auto AddTime(nanoseconds position, nanoseconds elapsed, nanoseconds duration, AnimationMode mode) noexcept -> nanoseconds
        {
            const auto remaining = duration - position;

            if (elapsed < remaining)
            {
                return position + elapsed;
            }

            return mode == AnimationMode::Loop ? (elapsed - remaining) % duration : duration;
        }
    }

    SpriteAnimation::SpriteAnimation(AnimationMode mode) noexcept : mode_{mode}
    {
    }

    auto SpriteAnimation::create(std::span<const SpriteFrame> frames, AnimationMode mode) -> std::expected<SpriteAnimation, Error>
    {
        if (std::empty(frames) || (mode != AnimationMode::Loop && mode != AnimationMode::Once))
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidAnimation, .message = "An animation needs frames and a valid playback mode"}};
        }

        SpriteAnimation animation{mode};
        animation.frames_.reserve(std::size(frames));
        nanoseconds end{};

        for (const auto& frame : frames)
        {
            if (frame.duration <= nanoseconds::zero() || frame.duration > nanoseconds::max() - end)
            {
                return std::unexpected{
                    Error{.code = ErrorCode::InvalidAnimation, .message = "Frame durations must be positive and their sum must fit in nanoseconds"}};
            }

            end += frame.duration;
            animation.frames_.push_back({.source = frame.source, .end = end});
        }

        return animation;
    }

    auto SpriteAnimation::source() const noexcept -> TextureRect
    {
        return std::empty(frames_) ? TextureRect{} : frames_[frameIndex()].source;
    }

    auto SpriteAnimation::frameIndex() const noexcept -> std::size_t
    {
        if (std::empty(frames_))
        {
            return 0;
        }

        // Frame ends are exclusive. A completed one-shot stays on its last frame.
        const auto frame = std::ranges::upper_bound(frames_, position_, {}, &Frame::end);
        return frame == std::end(frames_) ? std::size(frames_) - 1 : static_cast<std::size_t>(frame - std::begin(frames_));
    }

    auto SpriteAnimation::advance(nanoseconds elapsed) noexcept -> void
    {
        if (paused_ || finished() || elapsed <= nanoseconds::zero())
        {
            return;
        }

        const auto duration = frames_.back().end;

        if (speed_ == 1.0F)
        {
            position_ = AddTime(position_, elapsed, duration, mode_);
            return;
        }

        // Convert the binary speed to a whole multiplier. Each halving leaves at most one tick to scale separately.
        double multiplier = speed_;

        while (std::trunc(multiplier) != multiplier && elapsed.count() > 0)
        {
            fraction_ += static_cast<double>(elapsed.count() % 2) * multiplier;
            elapsed /= 2;
            multiplier *= 2;
        }

        double ticks{};
        fraction_ = std::modf(fraction_, &ticks);
        position_ = AddTime(position_, nanoseconds{static_cast<nanoseconds::rep>(ticks)}, duration, mode_);

        // Double and add within the clip. Even an extreme speed never needs a wider tick count or a loop per frame.
        while (multiplier > 1 && elapsed.count() > 0)
        {
            if (std::fmod(multiplier, 2) != 0)
            {
                position_ = AddTime(position_, elapsed, duration, mode_);
            }

            elapsed = AddTime(elapsed % duration, elapsed, duration, mode_);
            multiplier = std::floor(multiplier / 2);
        }

        position_ = AddTime(position_, elapsed, duration, mode_);
    }

    auto SpriteAnimation::getSpeed() const noexcept -> float
    {
        return speed_;
    }

    auto SpriteAnimation::setSpeed(float speed) -> std::expected<void, Error>
    {
        if (!std::isfinite(speed) || speed <= 0)
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidAnimation, .message = "Animation speed must be finite and positive"}};
        }

        speed_ = speed;
        return {};
    }

    auto SpriteAnimation::pause() noexcept -> void
    {
        paused_ = true;
    }

    auto SpriteAnimation::resume() noexcept -> void
    {
        paused_ = false;
    }

    auto SpriteAnimation::paused() const noexcept -> bool
    {
        return paused_;
    }

    auto SpriteAnimation::finished() const noexcept -> bool
    {
        return std::empty(frames_) || position_ == frames_.back().end;
    }

    auto SpriteAnimation::restart() noexcept -> void
    {
        position_ = {};
        fraction_ = 0;
        paused_ = false;
    }
}
