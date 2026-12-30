#pragma once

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
        auto expectTextInputArea(SDL_Rect expected, int offset = 0) const -> void;
        auto SetUp() -> void override;

    private:
        std::expected<fungl::Window, fungl::Error> window_;
        SDL_WindowID windowId_{};
    };
}
