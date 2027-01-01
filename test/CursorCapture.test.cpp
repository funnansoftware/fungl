#include <SDL3/SDL.h>

#include "Test.h"

import std;
import fungl;

#include "support/InputWindow.h"
#include "support/WindowTestAccess.h"

namespace
{
    using CursorCapture = test::InputWindow;
}

GPU_TEST_F(CursorCapture, ReleasesOutsideOnTheLastButtonEvenWhenTheWindowMoves)
{
    using Button = fungl::EventMouse::Button;
    using Type = fungl::EventMouse::Type;
    constexpr fungl::Point outside{.x = -10, .y = 40};
    ASSERT_TRUE(window().processEvents());
    window().sendEvent(fungl::EventMouse{.type = Type::ButtonPressed, .button = Button::Left});
    window().sendEvent(fungl::EventMouse{.type = Type::ButtonPressed, .button = Button::Right});
    window().sendEvent(fungl::EventMouse{.type = Type::Left});
    window().sendEvent(fungl::EventMouse{.type = Type::ButtonReleased, .position = outside, .button = Button::Right});
    window().sendEvent(fungl::EventMouse{.type = Type::ButtonReleased, .position = outside, .button = Button::Left});
    test::BeginCapture(window());
    auto moved = std::move(window());
    std::vector<fungl::Point> released;
    moved.handleEvent(
        [&](const fungl::EventMouse& event)
        {
            if (event.type == Type::ButtonReleased && event.position.x < 0)
            {
                released.push_back(event.position);
                EXPECT_EQ(test::HasCaptureOwner(moved), event.button == Button::Right);
            }
        });
    ASSERT_TRUE(moved.processEvents());
    EXPECT_EQ(std::size(released), 2U);
    EXPECT_FALSE(test::HasCaptureOwner(moved));
}

GPU_TEST_F(CursorCapture, OnlyTheCurrentOwnerEndsCaptureOnLossOfFocusRelativeModeAndClose)
{
    using Type = fungl::EventWindow::Type;
    auto other = fungl::Window::create({.flags = fungl::WindowFlags::Hidden});
    ASSERT_TRUE(other) << other.error().message;
    ASSERT_TRUE(window().processEvents());
    ASSERT_TRUE(other->processEvents());

    test::BeginCapture(window());
    other->sendEvent(fungl::EventWindow{.type = Type::LostFocus});
    ASSERT_TRUE(other->processEvents());
    EXPECT_TRUE(other->setMouseCaptured(false));
    EXPECT_TRUE(test::HasCaptureOwner(*other));

    for (const auto type : {Type::LostFocus, Type::Hidden, Type::Minimized, Type::Backgrounding, Type::Backgrounded})
    {
        test::BeginCapture(window());
        window().sendEvent(fungl::EventWindow{.type = type});
        ASSERT_TRUE(window().processEvents());
        EXPECT_FALSE(test::HasCaptureOwner(*other));
    }

    test::BeginCapture(window());
    ASSERT_TRUE(window().setRelativeMouse(true));
    EXPECT_FALSE(test::HasCaptureOwner(*other));
    ASSERT_TRUE(window().setRelativeMouse(false));

    test::BeginCapture(window());
    window().close();
    EXPECT_FALSE(test::HasCaptureOwner(*other));
}

GPU_TEST_F(CursorCapture, AnotherWindowCanPumpAFocusLossWithoutReleasingTheNextCaptureTwice)
{
    auto other = fungl::Window::create({.flags = fungl::WindowFlags::Hidden});
    ASSERT_TRUE(other) << other.error().message;
    ASSERT_TRUE(window().processEvents());
    ASSERT_TRUE(other->processEvents());
    test::BeginCapture(window());
    SDL_Event event{};
    event.window.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    event.window.windowID = windowId();
    ASSERT_TRUE(SDL_PushEvent(&event)) << SDL_GetError();
    ASSERT_TRUE(other->processEvents());
    EXPECT_FALSE(test::HasCaptureOwner(*other));

    // A capture requested after the loss was routed must survive its delayed callback.
    test::BeginCapture(window());
    ASSERT_TRUE(window().processEvents());
    EXPECT_TRUE(test::HasCaptureOwner(*other));
}
