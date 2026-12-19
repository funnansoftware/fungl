#include <SDL3/SDL.h>

#include "Test.h"

import std;
import fungl;

namespace
{
    constexpr int synchronousRedraw = 1;

    class Window : public ::testing::Test
    {
    protected:
        fungl::Window window_;

        [[nodiscard]] auto pushWindowEvent(SDL_EventType type, Sint32 data1 = 0) const -> bool
        {
            SDL_Event event{};
            event.window.type = type;
            event.window.windowID = windowId_;
            event.window.data1 = data1;
            return SDL_PushEvent(&event);
        }

    private:
        auto SetUp() -> void override
        {
            // Identify the fixture window before a test opens any other windows.
            using WindowList = std::unique_ptr<SDL_Window*[], decltype(&SDL_free)>;
            int count{};
            const WindowList windows{SDL_GetWindows(&count), SDL_free};
            ASSERT_TRUE(windows) << SDL_GetError();
            ASSERT_EQ(count, 1);
            windowId_ = SDL_GetWindowID(windows[0]);
            ASSERT_NE(windowId_, 0u) << SDL_GetError();
        }

        SDL_WindowID windowId_{};
    };

    struct RedrawFailure : std::exception
    {
    };
}

GPU_TEST_F(Window, RedrawsOnlyTheResizingWindowBeforePolling)
{
    int redraws{};
    int otherRedraws{};
    fungl::Window second;
    second.handleEvent(
        [&otherRedraws](const fungl::EventWindow& event)
        {
            if (event.type == fungl::EventWindow::Type::RedrawRequested)
            {
                ++otherRedraws;
            }
        });
    window_.handleEvent(
        [this, &redraws](const fungl::EventWindow& event)
        {
            if (event.type == fungl::EventWindow::Type::RedrawRequested)
            {
                ++redraws;
                window_.clear();
                window_.display();
            }
        });

    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED)) << SDL_GetError();
    EXPECT_EQ(redraws, 0);

    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED, synchronousRedraw)) << SDL_GetError();
    EXPECT_EQ(redraws, 1);
    EXPECT_EQ(otherRedraws, 0);
    window_.processEvents();
    EXPECT_EQ(redraws, 1);
}

GPU_TEST_F(Window, ReportsRedrawErrorsOnTheNextPoll)
{
    window_.handleEvent(
        [](const fungl::EventWindow& event)
        {
            if (event.type == fungl::EventWindow::Type::RedrawRequested)
            {
                throw RedrawFailure{};
            }
        });

    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED, synchronousRedraw)) << SDL_GetError();
    EXPECT_THROW(window_.processEvents(), RedrawFailure);
    EXPECT_NO_THROW(window_.processEvents());
}

GPU_TEST_F(Window, ReportsRedrawErrorsEvenWhenTheHandlerClosesTheWindow)
{
    window_.handleEvent(
        [this](const fungl::EventWindow& event)
        {
            if (event.type == fungl::EventWindow::Type::RedrawRequested)
            {
                window_.close();
                throw RedrawFailure{};
            }
        });

    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_EXPOSED, synchronousRedraw)) << SDL_GetError();
    EXPECT_FALSE(window_.isOpen());
    EXPECT_THROW(window_.processEvents(), RedrawFailure);
    EXPECT_NO_THROW(window_.processEvents());
    EXPECT_EQ(window_.getSize().width, 0);
}

GPU_TEST_F(Window, RoutesCloseToItsOwnerAndKeepsTheOtherWindowDrawable)
{
    int closeRequests{};
    fungl::Window second;
    window_.handleEvent(
        [this, &closeRequests](const fungl::EventWindow& event)
        {
            if (event.type == fungl::EventWindow::Type::Closed)
            {
                ++closeRequests;
                window_.close();
            }
        });

    ASSERT_TRUE(pushWindowEvent(SDL_EVENT_WINDOW_CLOSE_REQUESTED)) << SDL_GetError();
    second.processEvents();
    EXPECT_TRUE(window_.isOpen());
    ASSERT_TRUE(second.isOpen());
    EXPECT_EQ(closeRequests, 0);
    window_.processEvents();
    EXPECT_FALSE(window_.isOpen());
    EXPECT_EQ(closeRequests, 1);

    second.clear();
    second.draw(fungl::Triangle{fungl::Vertex{10, 10}, fungl::Vertex{80, 10}, fungl::Vertex{10, 80}});
    second.display();
    second.handleEvent([](const fungl::EventWindow&) {});
    second.handleEvent(nullptr);
    second.sendEvent(fungl::EventWindow{fungl::EventWindow::Type::Closed});
    second.processEvents();
    EXPECT_FALSE(second.isOpen());

    fungl::Window reopened;
    reopened.display();
    reopened.close();
    reopened.close();
    EXPECT_FALSE(reopened.isOpen());
}
