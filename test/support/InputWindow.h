#ifndef FUNGL_TEST_SUPPORT_INPUT_WINDOW_H
#define FUNGL_TEST_SUPPORT_INPUT_WINDOW_H

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

import std;
import fungl;

namespace test
{
    class InputWindow : public ::testing::Test
    {
    protected:
        using WindowList = std::unique_ptr<SDL_Window*, decltype(&SDL_free)>;

        [[nodiscard]] auto window() -> fungl::Window&
        {
            return *window_;
        }

        [[nodiscard]] auto windowId() const -> SDL_WindowID
        {
            return windowId_;
        }

        auto SetUp() -> void override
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

    private:
        std::expected<fungl::Window, fungl::Error> window_{fungl::Window::create()};
        SDL_WindowID windowId_{};
    };
}

#endif
