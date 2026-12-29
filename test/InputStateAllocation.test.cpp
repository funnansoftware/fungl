#include "Test.h"

import std;
import fungl;

#include "support/AllocationFailure.h"

UNIT_TEST(InputStateAllocation, FailedContactInsertionCanRetryWithoutDuplicatingThePress)
{
    fungl::InputState input;
    const auto press = [&] { input.handleEvent(fungl::EventTouch{}); };
    // Fail the second allocation, after recording the transition.
    ASSERT_TRUE(test::ThrowsBadAlloc(press, 2));
    EXPECT_TRUE(std::empty(input.touches()));
    EXPECT_TRUE(std::empty(input.touchesPressed()));

    press();
    EXPECT_EQ(std::size(input.touches()), 1U);
    EXPECT_EQ(std::size(input.touchesPressed()), 1U);
}

UNIT_TEST(InputStateAllocation, FailedReleaseKeepsTheContactActiveForRetry)
{
    fungl::InputState input;
    input.handleEvent(fungl::EventTouch{});
    const auto release = [&] { input.handleEvent(fungl::EventTouch{.type = fungl::EventTouch::Type::Released}); };
    ASSERT_TRUE(test::ThrowsBadAlloc(release));
    EXPECT_TRUE(input.touch(0, 0));
    EXPECT_FALSE(input.released(0, 0));

    release();
    EXPECT_FALSE(input.touch(0, 0));
    EXPECT_TRUE(input.released(0, 0));
}
