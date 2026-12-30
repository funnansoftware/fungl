#include "InputWindow.h"

namespace test
{
    InputWindow::InputWindow() : window_{fungl::Window::create()}
    {
    }

    auto InputWindow::window() -> fungl::Window&
    {
        return *window_;
    }

    auto InputWindow::windowId() const -> SDL_WindowID
    {
        return windowId_;
    }

    auto InputWindow::expectTextInputArea(SDL_Rect expected, int offset) const -> void
    {
        SDL_Rect actual{};
        int cursor{};
        ASSERT_TRUE(SDL_GetTextInputArea(SDL_GetWindowFromID(windowId()), &actual, &cursor)) << SDL_GetError();
        EXPECT_EQ(actual.x, expected.x);
        EXPECT_EQ(actual.y, expected.y);
        EXPECT_EQ(actual.w, expected.w);
        EXPECT_EQ(actual.h, expected.h);
        EXPECT_EQ(cursor, offset);
    }

    auto InputWindow::SetUp() -> void
    {
        ASSERT_TRUE(window_) << window_.error().message;

        // Identify the fixture window before a test opens any other windows.
        int count{};
        const WindowList windows{SDL_GetWindows(&count), SDL_free};
        ASSERT_TRUE(windows) << SDL_GetError();
        ASSERT_EQ(count, 1);
        windowId_ = SDL_GetWindowID(*windows);
        ASSERT_NE(windowId_, 0U) << SDL_GetError();
    }
}
