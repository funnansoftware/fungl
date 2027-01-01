#include "Test.h"

#include "../example/meteorcourier/Simulation.h"

namespace
{
    using namespace std::chrono_literals;
    using enum Flight::Phase;
    constexpr auto SixSteps = 50ms;

    [[nodiscard]] auto Contact(fungl::Point direction, int frame) -> FlightEvents
    {
        Simulation simulation;

        for (int i = 1; i < frame; ++i)
        {
            std::ignore = simulation.advance(SixSteps, {.move = direction, .start = i == 1});
        }

        const auto events = simulation.advance(SixSteps, {.move = direction});
        const auto after = simulation.advance(SixSteps, {.move = direction});
        EXPECT_FALSE(after.hit);
        EXPECT_EQ(after.pickups, 0);
        return events;
    }
}

UNIT_TEST(Simulation, KeepsCommandsInPollOrderUntilTheNextStep)
{
    Simulation simulation;
    std::ignore = simulation.advance(2ms, {.start = true});
    std::ignore = simulation.advance(2ms, {.pause = true});
    EXPECT_EQ(simulation.state().phase, Ready);

    // Launch followed by pause leaves the ship stopped even with six steps due.
    std::ignore = simulation.advance(SixSteps - 4ms, {});
    EXPECT_EQ(simulation.state().phase, Paused);
    std::ignore = simulation.advance(1s, {.start = true});
    EXPECT_EQ(simulation.state().phase, Flying);
    std::ignore = simulation.advance(SixSteps, {});
    EXPECT_EQ(simulation.state().phase, Flying);
}

UNIT_TEST(Simulation, DelaysPendingLaunchWhileLoading)
{
    Simulation simulation;
    std::ignore = simulation.advance(1ms, {.start = true});
    std::ignore = simulation.advance(SixSteps, {.pause = true}, true);
    EXPECT_EQ(simulation.state().phase, Ready);
    std::ignore = simulation.advance(SixSteps, {});
    EXPECT_EQ(simulation.state().phase, Flying);
}

UNIT_TEST(Simulation, RemembersLaunchDuringAFileReadUntilReadyOrFocusLoss)
{
    Simulation simulation;
    std::ignore = simulation.advance(SixSteps, {.start = true}, true);
    std::ignore = simulation.advance(SixSteps, {}, true);
    EXPECT_EQ(simulation.state().phase, Ready);
    EXPECT_GT(simulation.animationTime(), SixSteps);
    std::ignore = simulation.advance(SixSteps, {});
    EXPECT_EQ(simulation.state().phase, Flying);

    Simulation interrupted;
    std::ignore = interrupted.advance(SixSteps, {.start = true}, true);
    interrupted.loseFocus();
    std::ignore = interrupted.advance(SixSteps, {});
    EXPECT_EQ(interrupted.state().phase, Ready);
}

UNIT_TEST(Simulation, FocusLossCancelsPendingCommandsAndResumeSkipsPausedTime)
{
    Simulation simulation;
    std::ignore = simulation.advance(1ms, {.start = true});
    simulation.loseFocus();
    std::ignore = simulation.advance(1s, {});
    EXPECT_EQ(simulation.state().phase, Ready);

    std::ignore = simulation.advance(SixSteps, {.start = true});
    const float elapsed = simulation.state().elapsed;
    simulation.loseFocus();
    EXPECT_EQ(simulation.state().phase, Paused);
    std::ignore = simulation.advance(1s, {});
    std::ignore = simulation.advance(1s, {.pause = true});
    EXPECT_EQ(simulation.state().phase, Flying);
    EXPECT_FLOAT_EQ(simulation.state().elapsed, elapsed);
    std::ignore = simulation.advance(SixSteps, {});
    EXPECT_GT(simulation.state().elapsed, elapsed);
}

UNIT_TEST(Simulation, LimitsCatchUpToSixStepsUsingTheLatestSteering)
{
    Simulation stalled;
    std::ignore = stalled.advance(1ms, {.move = {.x = -1}, .start = true});
    constexpr Actions steer{.move = {.x = 1}};
    std::ignore = stalled.advance(1s - 1ms, steer);

    // Each of these six frames advances exactly one step at 120 Hz.
    Simulation smooth;
    constexpr auto firstFrame = 9ms;
    std::ignore = smooth.advance(firstFrame, {.move = steer.move, .start = true});

    for (const auto duration : {8ms, 8ms, 9ms, 8ms, 8ms})
    {
        std::ignore = smooth.advance(duration, steer);
    }

    EXPECT_FLOAT_EQ(stalled.state().elapsed, 0.05F);
    EXPECT_EQ(stalled.animationTime(), SixSteps);
    EXPECT_EQ(stalled.state().ship, smooth.state().ship);
    EXPECT_FLOAT_EQ(stalled.state().bank, smooth.state().bank);
    EXPECT_FLOAT_EQ(stalled.state().elapsed, smooth.state().elapsed);
}

UNIT_TEST(Simulation, ReportsContactsBeforeTheLastStepOfABatchExactlyOnce)
{
    // In the starting course the crystal touches on step 69 and the meteor on step 65.
    constexpr int crystalFrame = 12;
    constexpr int meteorFrame = 11;
    constexpr fungl::Point toCrystal{.x = -0.19F, .y = -0.97F};
    constexpr fungl::Point toMeteor{.x = 0.94F, .y = -0.35F};
    const auto crystal = Contact(toCrystal, crystalFrame);
    EXPECT_EQ(crystal.pickups, 1);
    EXPECT_FALSE(crystal.hit);
    const auto meteor = Contact(toMeteor, meteorFrame);
    EXPECT_EQ(meteor.pickups, 0);
    EXPECT_TRUE(meteor.hit);
}

UNIT_TEST(Simulation, InterpolatesOnlyTheDrawingAndFreezesItAcrossPause)
{
    Simulation simulation;
    const auto origin = simulation.state().ship;
    const float meteorY = simulation.state().bodies.front().position.y;
    constexpr auto firstFrame = 10ms;
    constexpr auto toHalfStep = 2500us;
    std::ignore = simulation.advance(firstFrame, {.move = {.x = 1}, .start = true});
    const auto ship = simulation.state().ship;
    const auto currentY = simulation.state().bodies.front().position.y;

    // One full step plus half a step. The second poll only changes the drawing.
    std::ignore = simulation.advance(toHalfStep, {});
    const auto& frame = simulation.renderState();
    const auto halfway = fungl::Lerp(origin, ship, 0.5F);
    EXPECT_EQ(frame.ship, halfway);
    EXPECT_FLOAT_EQ(frame.bodies.front().position.y, std::midpoint(meteorY, currentY));
    EXPECT_EQ(simulation.state().ship, ship);
    EXPECT_FLOAT_EQ(simulation.state().bodies.front().position.y, currentY);
    const auto time = simulation.animationTime();
    EXPECT_EQ(time, firstFrame + toHalfStep);

    std::ignore = simulation.advance(firstFrame / 2, {.pause = true});
    ASSERT_EQ(simulation.state().phase, Paused);
    std::ignore = simulation.advance(1s, {});
    EXPECT_EQ(simulation.renderState().ship, halfway);
    EXPECT_EQ(simulation.renderState().elapsed, simulation.state().elapsed);
    EXPECT_EQ(simulation.animationTime(), time);
    std::ignore = simulation.advance(1s, {.start = true});
    EXPECT_EQ(simulation.renderState().ship, halfway);
    EXPECT_EQ(simulation.animationTime(), time);
    std::ignore = simulation.advance(1ns, {});
    EXPECT_EQ(simulation.animationTime(), time + 1ns);
}

UNIT_TEST(Simulation, SuspensionDropsPendingCommandsAndElapsedTimeUntilExplicitRestart)
{
    Simulation simulation;
    std::ignore = simulation.advance(1ms, {.start = true});
    simulation.suspend();
    EXPECT_TRUE(simulation.suspended());
    std::ignore = simulation.advance(1h, {.start = true});
    simulation.resume();
    std::ignore = simulation.advance(1h, {});
    EXPECT_EQ(simulation.state().phase, Ready);
    EXPECT_EQ(simulation.animationTime(), 1ms);
    std::ignore = simulation.advance(SixSteps, {.start = true});
    ASSERT_EQ(simulation.state().phase, Flying);
    const auto before = simulation.animationTime();
    simulation.suspend();
    simulation.suspend();
    simulation.resume();
    EXPECT_FALSE(simulation.suspended());
    std::ignore = simulation.advance(1h, {});
    EXPECT_EQ(simulation.animationTime(), before);
    EXPECT_EQ(simulation.state().phase, Paused);
    std::ignore = simulation.advance(1h, {.start = true});
    EXPECT_EQ(simulation.animationTime(), before);
    EXPECT_EQ(simulation.state().phase, Flying);
}
