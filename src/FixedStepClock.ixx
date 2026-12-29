export module fungl:fixed_step_clock;

import std;
import :fixed_step_frame;

export namespace fungl
{
    // The caller supplies elapsed time once per frame. Presentation and input stay independent.
    class FixedStepClock
    {
    public:
        static constexpr int DefaultStepsPerSecond = 60;
        static constexpr int DefaultMaxSteps = 8;

        // Both settings have a minimum of one.
        explicit constexpr FixedStepClock(int stepsPerSecond = DefaultStepsPerSecond, int maxSteps = DefaultMaxSteps) noexcept
            : rate_{std::max(1, stepsPerSecond)}, maxSteps_{std::max(1, maxSteps)}
        {
        }

        [[nodiscard]] constexpr auto step() const noexcept -> std::chrono::duration<double>
        {
            return std::chrono::duration<double>{1.0 / rate_};
        }

        [[nodiscard]] constexpr auto advance(std::chrono::nanoseconds elapsed) noexcept -> FixedStepFrame
        {
            using Nanoseconds = std::chrono::nanoseconds;
            const auto delta = paused_ ? Nanoseconds::zero() : std::max(elapsed, Nanoseconds::zero());

            // Count billionths of a step so rates like 60 and 144 Hz never round a tick to whole nanoseconds.
            // Split off whole seconds before multiplying to keep even the longest input in range.
            constexpr auto unitsPerStep = Nanoseconds::period::den;
            const auto seconds = std::min<std::int64_t>(delta.count() / unitsPerStep, maxSteps_);
            const auto units = remainder_ + ((delta.count() % unitsPerStep) * rate_);
            const auto due = (seconds * rate_) + (units / unitsPerStep);
            remainder_ = units % unitsPerStep;

            // Drop excess whole steps without throwing away the fractional progress.
            return {.delta = delta,
                    .steps = static_cast<int>(std::min<std::int64_t>(due, maxSteps_)),
                    .interpolation = static_cast<double>(remainder_) / unitsPerStep};
        }

        constexpr auto pause() noexcept -> void
        {
            paused_ = true;
        }

        constexpr auto resume() noexcept -> void
        {
            paused_ = false;
        }

        [[nodiscard]] constexpr auto paused() const noexcept -> bool
        {
            return paused_;
        }

        // Discard the partial step without changing the pause state.
        constexpr auto reset() noexcept -> void
        {
            remainder_ = 0;
        }

    private:
        int rate_;
        int maxSteps_;
        std::int64_t remainder_{};
        bool paused_{};
    };
}
