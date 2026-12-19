#include <SDL3/SDL.h>
#include <gtest/gtest.h>

import std;
import fungl;

namespace
{
    constexpr int synchronousRedraw = 1;

    auto onlyWindowId() -> SDL_WindowID
    {
        using WindowList = std::unique_ptr<SDL_Window*[], decltype(&SDL_free)>;
        int count{};
        const WindowList windows{SDL_GetWindows(&count), SDL_free};
        return windows && count == 1 ? SDL_GetWindowID(windows[0]) : SDL_WindowID{};
    }

    auto pushRedrawEvent() -> void
    {
        SDL_Event expose{};
        expose.type = SDL_EVENT_WINDOW_EXPOSED;
        expose.window.windowID = onlyWindowId();
        ASSERT_NE(expose.window.windowID, 0u);
        expose.window.data1 = synchronousRedraw;
        ASSERT_TRUE(SDL_PushEvent(&expose)) << SDL_GetError();
    }

    struct RedrawFailure : std::exception
    {
    };
}

TEST(Window, RedrawsOnlyTheResizingWindowBeforePolling)
{
    fungl::Window first;
    const auto id = onlyWindowId();
    ASSERT_NE(id, 0u);
    fungl::Window second;
    int redraws{};
    int otherRedraws{};
    second.handleEvent(
        [&otherRedraws](const fungl::EventWindow& event)
        {
            if (event.type == fungl::EventWindow::Type::RedrawRequested)
            {
                ++otherRedraws;
            }
        });
    first.handleEvent(
        [&first, &redraws](const fungl::EventWindow& event)
        {
            if (event.type == fungl::EventWindow::Type::RedrawRequested)
            {
                ++redraws;
                first.clear();
                first.display();
            }
        });

    SDL_Event expose{};
    expose.type = SDL_EVENT_WINDOW_EXPOSED;
    expose.window.windowID = id;
    ASSERT_TRUE(SDL_PushEvent(&expose)) << SDL_GetError();
    EXPECT_EQ(redraws, 0);

    expose.window.data1 = synchronousRedraw;
    ASSERT_TRUE(SDL_PushEvent(&expose)) << SDL_GetError();
    EXPECT_EQ(redraws, 1);
    EXPECT_EQ(otherRedraws, 0);
    first.processEvents();
    EXPECT_EQ(redraws, 1);
}

TEST(Window, ReportsRedrawErrorsOnTheNextPoll)
{
    fungl::Window window;
    window.handleEvent(
        [](const fungl::EventWindow& event)
        {
            if (event.type == fungl::EventWindow::Type::RedrawRequested)
            {
                throw RedrawFailure{};
            }
        });

    ASSERT_NO_FATAL_FAILURE(pushRedrawEvent());
    EXPECT_THROW(window.processEvents(), RedrawFailure);
    EXPECT_NO_THROW(window.processEvents());
}

TEST(Window, ReportsRedrawErrorsEvenWhenTheHandlerClosesTheWindow)
{
    fungl::Window window;
    window.handleEvent(
        [&window](const fungl::EventWindow& event)
        {
            if (event.type == fungl::EventWindow::Type::RedrawRequested)
            {
                window.close();
                throw RedrawFailure{};
            }
        });

    ASSERT_NO_FATAL_FAILURE(pushRedrawEvent());
    EXPECT_FALSE(window.isOpen());
    EXPECT_THROW(window.processEvents(), RedrawFailure);
    EXPECT_NO_THROW(window.processEvents());
    EXPECT_EQ(window.getSize().width, 0);
}

TEST(Window, RoutesCloseToItsOwnerAndKeepsTheOtherWindowDrawable)
{
    fungl::Window first;
    const auto id = onlyWindowId();
    ASSERT_NE(id, 0u);
    fungl::Window second;
    int closeRequests{};
    first.handleEvent(
        [&first, &closeRequests](const fungl::EventWindow& event)
        {
            if (event.type == fungl::EventWindow::Type::Closed)
            {
                ++closeRequests;
                first.close();
            }
        });

    SDL_Event request{};
    request.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    request.window.windowID = id;
    ASSERT_TRUE(SDL_PushEvent(&request)) << SDL_GetError();
    second.processEvents();
    EXPECT_TRUE(first.isOpen());
    ASSERT_TRUE(second.isOpen());
    EXPECT_EQ(closeRequests, 0);
    first.processEvents();
    EXPECT_FALSE(first.isOpen());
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
