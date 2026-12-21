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

        InputWindow();
        [[nodiscard]] auto window() -> fungl::Window&;
        [[nodiscard]] auto windowId() const -> SDL_WindowID;
        auto SetUp() -> void override;

    private:
        std::expected<fungl::Window, fungl::Error> window_;
        SDL_WindowID windowId_{};
    };
}

#endif
