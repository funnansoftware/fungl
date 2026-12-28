#include "Test.h"

import std;
import fungl;

#include "support/WindowTestAccess.h"

namespace
{
    using std::chrono::nanoseconds;
    using namespace std::chrono_literals;

    constexpr float SixtyHertz = 60;
    constexpr nanoseconds SixtyHertzInterval{16'666'666};
    // Pacing aims for nine tenths of the interval.
    constexpr nanoseconds SixtyHertzTarget{14'999'999};
}

UNIT_TEST(WindowPresentation, WaitsForTheRestOfMostOfOneRefreshInterval)
{
    constexpr float fastRate = 240;
    constexpr nanoseconds fastTarget{3'749'999};
    EXPECT_EQ(test::PresentWait(0ns, SixtyHertz), SixtyHertzTarget);
    EXPECT_EQ(test::PresentWait(0ns, fastRate), fastTarget);
    EXPECT_EQ(test::PresentWait(5ms, SixtyHertz), SixtyHertzTarget - 5ms);
    // A concealed window that already takes half an interval per frame is still paced.
    EXPECT_EQ(test::PresentWait(SixtyHertzInterval / 2, SixtyHertz), SixtyHertzTarget - (SixtyHertzInterval / 2));
    EXPECT_EQ(test::PresentWait(SixtyHertzTarget - 1ns, SixtyHertz), 1ns);
}

UNIT_TEST(WindowPresentation, DoesNotDelayALoopThatIsAlreadyPaced)
{
    // Another window's vsync has used the interval, even when the reported rate is a little high.
    EXPECT_EQ(test::PresentWait(SixtyHertzTarget, SixtyHertz), 0ns);
    EXPECT_EQ(test::PresentWait(SixtyHertzInterval - 1ms, SixtyHertz), 0ns);
    EXPECT_EQ(test::PresentWait(SixtyHertzInterval, SixtyHertz), 0ns);
}

UNIT_TEST(WindowPresentation, DoesNotWaitOnceTheIntervalHasPassed)
{
    EXPECT_EQ(test::PresentWait(1s, SixtyHertz), 0ns);
    EXPECT_EQ(test::PresentWait(nanoseconds::max(), SixtyHertz), 0ns);
}

UNIT_TEST(WindowPresentation, FallsBackToSixtyHertzWithoutAUsableRate)
{
    for (const auto rate : {0.0F, -144.0F, -std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
    {
        SCOPED_TRACE(rate);
        EXPECT_EQ(test::PresentWait(0ns, rate), SixtyHertzTarget);
    }
}

UNIT_TEST(WindowPresentation, BoundsTheWaitForExtremeInput)
{
    EXPECT_EQ(test::PresentWait(0ns, std::numeric_limits<float>::denorm_min()), 900ms);
    EXPECT_EQ(test::PresentWait(0ns, std::numeric_limits<float>::max()), 0ns);
    EXPECT_EQ(test::PresentWait(0ns, std::numeric_limits<float>::infinity()), 0ns);
    // A clock that appears to run backwards waits no longer than the target.
    EXPECT_EQ(test::PresentWait(nanoseconds::min(), SixtyHertz), SixtyHertzTarget);
}

GPU_TEST(WindowPresentation, UndoesAModeSwitchThatWouldChangeTheSwapchainFormat)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;

    const auto rejected = test::SwitchPresentModeForAnotherFormat(*window);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, fungl::ErrorCode::WindowOperationFailed);
    EXPECT_FALSE(std::empty(rejected.error().message));

    // The window keeps the swapchain its pipelines were built for and still presents.
    EXPECT_TRUE(test::KeepsSwapchainFormat(*window));
    constexpr fungl::Size boxSize{.width = 16, .height = 16};
    window->draw(fungl::Rectangle{.size = boxSize});
    const auto shown = window->display();
    EXPECT_TRUE(shown) << shown.error().message;
    const auto restored = window->setPresentMode(fungl::PresentMode::VSync);
    EXPECT_TRUE(restored) << restored.error().message;
}
