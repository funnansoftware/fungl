#include <SDL3/SDL.h>

#include "Test.h"

import std;
import fungl;

#include "support/InputWindow.h"

namespace
{
    using WindowManagement = test::InputWindow;
    constexpr fungl::Size Minimum{.width = 240, .height = 120};
    constexpr fungl::Size Maximum{.width = 720, .height = 480};

    auto ExpectReportedFlags(const fungl::Window& window, SDL_Window* native) -> void
    {
        const auto flags = SDL_GetWindowFlags(native);
        EXPECT_EQ(window.isVisible(), (flags & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED)) == 0);
        EXPECT_EQ(window.hasFocus(), (flags & SDL_WINDOW_INPUT_FOCUS) != 0);
        EXPECT_EQ(window.isFullscreen(), (flags & SDL_WINDOW_FULLSCREEN) != 0);
        EXPECT_EQ(window.isMaximized(), (flags & SDL_WINDOW_MAXIMIZED) != 0);
        EXPECT_EQ(window.isMinimized(), (flags & SDL_WINDOW_MINIMIZED) != 0);
    }

    auto ExpectReportedState(const fungl::Window& window, SDL_Window* native) -> void
    {
        ExpectReportedFlags(window, native);
        int x{};
        int y{};
        ASSERT_TRUE(SDL_GetWindowPosition(native, &x, &y));
        EXPECT_EQ(window.position(), (fungl::Point{.x = static_cast<float>(x), .y = static_cast<float>(y)}));
        fungl::Size actual{};
        ASSERT_TRUE(SDL_GetWindowSize(native, &actual.width, &actual.height));
        EXPECT_EQ(window.size(), actual);
    }
}

UNIT_TEST(WindowManagement, RejectsContradictoryInitialLimitsBeforeOpeningAWindow)
{
    const auto invalid = fungl::Window::create({.minimumSize = Maximum, .maximumSize = Minimum});
    ASSERT_FALSE(invalid);
    EXPECT_EQ(invalid.error().code, fungl::ErrorCode::WindowCreationFailed);
    const auto negative = fungl::Window::create({.minimumSize = {.width = -1}});
    ASSERT_FALSE(negative);
    EXPECT_EQ(negative.error().code, fungl::ErrorCode::WindowCreationFailed);
}

GPU_TEST(WindowOptions, CreatesAHiddenWindowWithConstraintsAndCanRemoveALimit)
{
    using enum fungl::WindowFlags;
    auto result = fungl::Window::create({.size = Minimum, .flags = {Resizable, Hidden}, .minimumSize = Minimum, .maximumSize = Maximum});
    ASSERT_TRUE(result) << result.error().message;
    EXPECT_FALSE(result->isVisible());
    EXPECT_EQ(result->minimumSize(), Minimum);
    EXPECT_EQ(result->maximumSize(), Maximum);
    EXPECT_FALSE(result->setMinimumSize({Maximum.width + 1, 0}));
    EXPECT_FALSE(result->setMaximumSize({0, Minimum.height - 1}));
    EXPECT_EQ(result->minimumSize(), Minimum);
    EXPECT_EQ(result->maximumSize(), Maximum);
    EXPECT_TRUE(result->setMaximumSize({}));
    EXPECT_EQ(result->maximumSize(), fungl::Size{});
    EXPECT_TRUE(result->setMinimumSize({}));
    EXPECT_EQ(result->minimumSize(), fungl::Size{});
    EXPECT_TRUE(result->show());
    EXPECT_TRUE(result->hide());
}

GPU_TEST(WindowOptions, RestoresPlacementFromADisplaySnapshotTakenBeforeOpeningAWindow)
{
    const auto displays = fungl::Window::displays();
    ASSERT_TRUE(displays) << displays.error().message;
    ASSERT_FALSE(std::empty(*displays));
    constexpr fungl::Viewport saved{.position = {.x = 32000, .y = 32000}, .size = Minimum};
    const auto& primary = displays->front();
    const auto placement = primary.fit(saved);
    EXPECT_EQ(primary.fit(placement), placement);

    // Some compositors disallow application placement. Request it both ways.
    auto probe = fungl::Window::create({.size = placement.size, .flags = fungl::WindowFlags::Hidden});
    ASSERT_TRUE(probe) << probe.error().message;
    const auto placed = probe->setPosition(placement.position);
    auto restored = fungl::Window::create({.size = placement.size, .flags = fungl::WindowFlags::Hidden, .position = placement.position});

    if (!placed)
    {
        EXPECT_EQ(placed.error().code, fungl::ErrorCode::WindowOperationFailed);
        ASSERT_FALSE(restored);
        EXPECT_EQ(restored.error().code, fungl::ErrorCode::WindowCreationFailed);
        return;
    }

    ASSERT_TRUE(restored) << restored.error().message;
    ASSERT_TRUE(restored->processEvents());
    EXPECT_TRUE(restored->position());
    EXPECT_FALSE(restored->isVisible());
}

#ifdef _WIN32
GPU_TEST(WindowOptions, PlacesTheClientOriginOnTheFirstMoveAcrossWindowsDisplayScales)
{
    const auto displays = fungl::Window::displays();
    ASSERT_TRUE(displays) << displays.error().message;
    ASSERT_FALSE(std::empty(*displays));
    const auto& primary = displays->front();
    const auto other = std::ranges::find_if(*displays, [&](const fungl::Display& display) { return display.contentScale != primary.contentScale; });

    if (other == std::end(*displays))
    {
        GTEST_SKIP() << "Requires Windows displays with different scaling";
    }

    // Leave room for the window frame on both displays.
    constexpr fungl::Point inset{.x = 96, .y = 96};
    const auto first = primary.workArea.position + inset;
    const auto second = other->workArea.position + inset;
    using enum fungl::WindowFlags;
    auto window = fungl::Window::create({.size = {.width = 640, .height = 360}, .flags = {Resizable, Hidden}, .position = second});
    ASSERT_TRUE(window) << window.error().message;
    EXPECT_EQ(window->position(), second);

    for (const bool visible : {false, true})
    {
        if (visible)
        {
            ASSERT_TRUE(window->show());
        }

        for (const auto position : {first, second})
        {
            ASSERT_TRUE(window->setPosition(position));
            ASSERT_TRUE(window->processEvents());
            EXPECT_EQ(window->position(), position);
            EXPECT_EQ(window->isVisible(), visible);
        }
    }
}
#endif

GPU_TEST_F(WindowManagement, ReportsObservedStateEvenIfRequestsAreDelayedOrClamped)
{
    auto* const native = SDL_GetWindowFromID(windowId());
    ASSERT_NE(native, nullptr);
    ASSERT_TRUE(window().setMinimumSize(Minimum));
    ASSERT_TRUE(window().setMaximumSize(Maximum));
    ASSERT_TRUE(window().setSize({1, 1}));
    ExpectReportedState(window(), native);

    for (const auto request : {&fungl::Window::hide, &fungl::Window::show, &fungl::Window::raise, &fungl::Window::maximize, &fungl::Window::restore,
                               &fungl::Window::minimize, &fungl::Window::restore})
    {
        const auto result = (window().*request)();

        if (!result)
        {
            EXPECT_EQ(result.error().code, fungl::ErrorCode::WindowOperationFailed);
        }

        ExpectReportedState(window(), native);
    }

    ASSERT_TRUE(window().processEvents());
    ExpectReportedState(window(), native);
}

GPU_TEST_F(WindowManagement, InvalidRequestsLeaveTheWindowUsable)
{
    EXPECT_FALSE(window().setSize({}));
    EXPECT_FALSE(window().setSize({1, -1}));
    EXPECT_FALSE(window().setMinimumSize({0, -1}));
    EXPECT_FALSE(window().setMaximumSize({-1, 0}));
    EXPECT_FALSE(window().setPosition({.x = std::numeric_limits<float>::quiet_NaN()}));
    EXPECT_FALSE(window().setPosition({.y = std::numeric_limits<float>::max()}));
    EXPECT_TRUE(window().isOpen());
    ASSERT_TRUE(window().setSize(Maximum));
    ASSERT_TRUE(window().processEvents());

    constexpr fungl::Size iconSize{.width = 16, .height = 16};
    const auto icon = fungl::Image::create(iconSize);
    ASSERT_TRUE(icon);
    const auto result = window().setIcon(*icon);
    const auto withIcon = fungl::Window::create({.size = Minimum, .flags = fungl::WindowFlags::Hidden, .icon = *icon});

    if (!result)
    {
        // Some compositors only accept launcher or application bundle icons.
        EXPECT_EQ(result.error().code, fungl::ErrorCode::WindowOperationFailed);
        ASSERT_FALSE(withIcon);
        EXPECT_EQ(withIcon.error().code, fungl::ErrorCode::WindowCreationFailed);
    }
    else
    {
        EXPECT_TRUE(withIcon) << withIcon.error().message;
    }

    EXPECT_TRUE(window().isOpen());
}

GPU_TEST_F(WindowManagement, ClosedWindowsHaveEmptyStateAndIgnoreRequests)
{
    window().close();
    EXPECT_FALSE(window().isVisible());
    EXPECT_FALSE(window().isMinimized());
    EXPECT_FALSE(window().isMaximized());
    EXPECT_FALSE(window().isFullscreen());
    EXPECT_FALSE(window().hasFocus());
    EXPECT_EQ(window().position(), fungl::Point{});
    EXPECT_EQ(window().minimumSize(), fungl::Size{});
    EXPECT_EQ(window().maximumSize(), fungl::Size{});
    EXPECT_TRUE(window().setSize({}));
    EXPECT_TRUE(window().setPosition({}));
    EXPECT_TRUE(window().setMinimumSize(Minimum));
    EXPECT_TRUE(window().setMaximumSize(Maximum));
    EXPECT_TRUE(window().show());
    EXPECT_TRUE(window().hide());
    EXPECT_TRUE(window().raise());
    EXPECT_TRUE(window().minimize());
    EXPECT_TRUE(window().maximize());
    EXPECT_TRUE(window().restore());
}
