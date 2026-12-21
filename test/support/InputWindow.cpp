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
