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
}

UNIT_TEST(WindowPresentation, WaitsForTheRestOfOneRefreshInterval)
{
    constexpr float fastRate = 240;
    constexpr nanoseconds fastInterval{4'166'666};
    EXPECT_EQ(test::PresentWait(0ns, SixtyHertz), SixtyHertzInterval);
    EXPECT_EQ(test::PresentWait(0ns, fastRate), fastInterval);
    EXPECT_EQ(test::PresentWait(5ms, SixtyHertz), SixtyHertzInterval - 5ms);
}

UNIT_TEST(WindowPresentation, DoesNotDelayALoopThatIsAlreadyPaced)
{
    // Another window's vsync has used most of the interval.
    EXPECT_EQ(test::PresentWait(SixtyHertzInterval / 2, SixtyHertz), 0ns);
    EXPECT_EQ(test::PresentWait(10ms, SixtyHertz), 0ns);
    EXPECT_EQ(test::PresentWait(SixtyHertzInterval - 1ns, SixtyHertz), 0ns);
    EXPECT_GT(test::PresentWait((SixtyHertzInterval / 2) - 1ns, SixtyHertz), 0ns);
}

UNIT_TEST(WindowPresentation, DoesNotWaitOnceTheIntervalHasPassed)
{
    EXPECT_EQ(test::PresentWait(SixtyHertzInterval, SixtyHertz), 0ns);
    EXPECT_EQ(test::PresentWait(1s, SixtyHertz), 0ns);
    EXPECT_EQ(test::PresentWait(nanoseconds::max(), SixtyHertz), 0ns);
}

UNIT_TEST(WindowPresentation, FallsBackToSixtyHertzWithoutAUsableRate)
{
    for (const auto rate : {0.0F, -144.0F, -std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
    {
        SCOPED_TRACE(rate);
        EXPECT_EQ(test::PresentWait(0ns, rate), SixtyHertzInterval);
    }
}

UNIT_TEST(WindowPresentation, BoundsTheWaitForExtremeInput)
{
    EXPECT_EQ(test::PresentWait(0ns, std::numeric_limits<float>::denorm_min()), 1s);
    EXPECT_EQ(test::PresentWait(0ns, std::numeric_limits<float>::max()), 0ns);
    EXPECT_EQ(test::PresentWait(0ns, std::numeric_limits<float>::infinity()), 0ns);
    // A clock that appears to run backwards waits no longer than one interval.
    EXPECT_EQ(test::PresentWait(nanoseconds::min(), SixtyHertz), SixtyHertzInterval);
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
