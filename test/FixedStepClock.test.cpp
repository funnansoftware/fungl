#include "Test.h"

import std;
import fungl;

namespace
{
    using fungl::FixedStepClock;
    using std::chrono::nanoseconds;
    using namespace std::chrono_literals;

    constexpr int HundredHertz = 100;
}

UNIT_TEST(FixedStepClock, CarriesFractionalNanosecondsAcrossStepBoundaries)
{
    FixedStepClock clock;
    EXPECT_DOUBLE_EQ(clock.step().count(), 1.0 / 60);

    // Rounding a 60 Hz step down to whole nanoseconds would tick too soon.
    const auto early = clock.advance(16'666'666ns);
    EXPECT_EQ(early.steps, 0);
    EXPECT_LT(early.interpolation, 1);
    EXPECT_EQ(clock.advance(1ns).steps, 1);
    const auto exact = clock.advance(33'333'333ns);
    EXPECT_EQ(exact.steps, 2);
    EXPECT_DOUBLE_EQ(exact.interpolation, 0);
}

UNIT_TEST(FixedStepClock, UnevenFramesGiveTheSameStepsAndInterpolation)
{
    constexpr int sandRate = 144;
    FixedStepClock clock{sandRate};
    const auto first = clock.advance(17ms);
    const auto second = clock.advance(3ms);
    const auto third = clock.advance(30ms);
    const auto combined = FixedStepClock{sandRate}.advance(50ms);
    EXPECT_EQ(combined.steps, 7);
    EXPECT_DOUBLE_EQ(combined.interpolation, 0.2);
    EXPECT_EQ(first.steps + second.steps + third.steps, combined.steps);
    EXPECT_DOUBLE_EQ(third.interpolation, combined.interpolation);
}

UNIT_TEST(FixedStepClock, LimitsCatchUpAndKeepsOnlyTheFractionalRemainder)
{
    FixedStepClock clock{HundredHertz, 2};
    EXPECT_EQ(clock.advance(3ms).steps, 0);
    const auto stalled = clock.advance(104ms);
    EXPECT_EQ(stalled.delta, 104ms);
    EXPECT_EQ(stalled.steps, 2);
    EXPECT_DOUBLE_EQ(stalled.interpolation, 0.7);
    EXPECT_EQ(clock.advance(0ns).steps, 0);
    EXPECT_EQ(clock.advance(2ms).steps, 0);
    EXPECT_EQ(clock.advance(1ms).steps, 1);
}

UNIT_TEST(FixedStepClock, PausePreservesProgressAndIgnoresTimeUntilResume)
{
    FixedStepClock clock{HundredHertz};
    EXPECT_DOUBLE_EQ(clock.advance(4ms).interpolation, 0.4);
    clock.pause();
    EXPECT_TRUE(clock.paused());
    const auto paused = clock.advance(10s);
    EXPECT_EQ(paused.delta, 0ns);
    EXPECT_EQ(paused.steps, 0);
    EXPECT_DOUBLE_EQ(paused.interpolation, 0.4);
    clock.resume();
    EXPECT_FALSE(clock.paused());
    EXPECT_EQ(clock.advance(6ms).steps, 1);
}

UNIT_TEST(FixedStepClock, ResetClearsProgressWithoutResuming)
{
    FixedStepClock clock{HundredHertz};
    constexpr auto partial = 9ms;
    std::ignore = clock.advance(partial);
    clock.pause();
    clock.reset();
    EXPECT_TRUE(clock.paused());
    EXPECT_DOUBLE_EQ(clock.advance(10ms).interpolation, 0);
    clock.resume();
    EXPECT_EQ(clock.advance(1ms).steps, 0);
}

UNIT_TEST(FixedStepClock, ClampsNonpositiveSettingsAndIgnoresBackwardsTime)
{
    FixedStepClock clock{0, -1};
    EXPECT_DOUBLE_EQ(clock.step().count(), 1);
    EXPECT_EQ(clock.advance(2500ms).steps, 1);
    const auto backwards = clock.advance(nanoseconds::min());
    EXPECT_EQ(backwards.delta, 0ns);
    EXPECT_EQ(backwards.steps, 0);
    EXPECT_DOUBLE_EQ(backwards.interpolation, 0.5);
    EXPECT_EQ(clock.advance(500ms).steps, 1);
}

UNIT_TEST(FixedStepClock, CapsExtremeElapsedTimeAndRateWithoutOverflow)
{
    FixedStepClock clock{std::numeric_limits<int>::max()};
    const auto frame = clock.advance(nanoseconds::max());
    EXPECT_EQ(frame.delta, nanoseconds::max());
    EXPECT_EQ(frame.steps, 8);
    EXPECT_GE(frame.interpolation, 0);
    EXPECT_LT(frame.interpolation, 1);
}
