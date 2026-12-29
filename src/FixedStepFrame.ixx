export module fungl:fixed_step_frame;

import std;

export namespace fungl
{
    struct FixedStepFrame
    {
        // Elapsed time before the catch-up limit, or zero while paused.
        std::chrono::nanoseconds delta{};
        int steps{};
        // Fraction of a step left over, in [0, 1).
        double interpolation{};
    };
}
