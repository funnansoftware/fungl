#include <SDL3/SDL.h>

#include "Test.h"

import std;
import fungl;

#include "support/InputWindow.h"

namespace
{
    using Display = test::InputWindow;
}

UNIT_TEST(Display, FitsAnOversizedSavedWindowOnARemainingDisplayWithANegativeOrigin)
{
    constexpr fungl::Viewport workArea{.position = {.x = -1280, .y = 24}, .size = {.width = 1280, .height = 720}};
    const fungl::Display monitor{.name = "Remaining display", .workArea = workArea, .modes = {}};

    EXPECT_EQ(monitor.fit({.position = {1920, -1000}, .size = {2000, 900}}), workArea);
    constexpr fungl::Size size{.width = 200, .height = 160};
    EXPECT_EQ(monitor.fit({.position = {-2000, 800}, .size = size}), (fungl::Viewport{.position = {-1280, 584}, .size = size}));
    EXPECT_EQ(monitor.fit({.position = {0, 0}, .size = size}), (fungl::Viewport{.position = {-200, 24}, .size = size}));
    constexpr fungl::Viewport saved{.position = {.x = -850, .y = 80}, .size = size};
    EXPECT_EQ(monitor.fit(saved), saved);
    EXPECT_EQ(monitor.fit({}), fungl::Viewport{});
    EXPECT_EQ(fungl::Display{}.fit(saved), fungl::Viewport{});
}

GPU_TEST_F(Display, OwnsDisplaySnapshotsAndReportsTheDisplayContainingTheWindow)
{
    const auto id = window().displayId();
    ASSERT_TRUE(id);
    ASSERT_NE(*id, 0U);
    const auto displays = fungl::Window::displays();
    ASSERT_TRUE(displays) << displays.error().message;
    ASSERT_FALSE(std::empty(*displays));
    EXPECT_EQ(displays->front().id, SDL_GetPrimaryDisplay());
    ASSERT_TRUE(std::ranges::contains(*displays, *id, &fungl::Display::id));

    window().close();
    EXPECT_EQ(window().displayId(), 0U);

    for (const auto& display : *displays)
    {
        EXPECT_GT(display.contentScale, 0);
        EXPECT_GT(display.bounds.size.width, 0);
        EXPECT_GT(display.bounds.size.height, 0);
        EXPECT_GT(display.workArea.size.width, 0);
        EXPECT_GT(display.workArea.size.height, 0);
        EXPECT_GT(display.currentMode.size.width, 0);
        EXPECT_GT(display.currentMode.size.height, 0);
        EXPECT_GT(display.desktopMode.pixelDensity, 0);

        for (const auto& mode : display.modes)
        {
            EXPECT_GT(mode.size.width, 0);
            EXPECT_GT(mode.size.height, 0);
            EXPECT_GT(mode.pixelDensity, 0);
            EXPECT_GE(mode.refreshRate, 0);
        }
    }
}
