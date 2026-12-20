#include <SDL3/SDL.h>

#include "Test.h"

import std;
import fungl;

#include "support/InputWindow.h"

namespace
{
    class EventGamepad : public test::InputWindow
    {
    protected:
        using Event = fungl::EventGamepad;

        SDL_JoystickID device_{};
        bool hostInitialized_{};

        [[nodiscard]] auto attachGamepad() -> bool
        {
            SDL_VirtualJoystickDesc description{};
            SDL_INIT_INTERFACE(&description);
            description.type = SDL_JOYSTICK_TYPE_GAMEPAD;
            description.naxes = SDL_GAMEPAD_AXIS_COUNT;
            description.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
            device_ = SDL_AttachVirtualJoystick(&description);
            return device_ != 0;
        }

        [[nodiscard]] auto collect(std::vector<Event>& events) const
        {
            return [this, &events](const Event& event)
            {
                if (event.device == device_)
                {
                    events.push_back(event);
                }
            };
        }

        [[nodiscard]] static auto focus(SDL_WindowID id) -> bool
        {
            SDL_Event event{};
            event.window.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
            event.window.windowID = id;
            return SDL_PushEvent(&event);
        }

        [[nodiscard]] auto pushAxis(SDL_GamepadAxis axis, Sint16 value) const -> bool
        {
            SDL_Event event{};
            event.gaxis.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
            event.gaxis.which = device_;
            event.gaxis.axis = static_cast<Uint8>(axis);
            event.gaxis.value = value;
            return SDL_PushEvent(&event);
        }

    private:
        auto TearDown() -> void override
        {
            if (device_ && SDL_IsJoystickVirtual(device_))
            {
                EXPECT_TRUE(SDL_DetachVirtualJoystick(device_)) << SDL_GetError();
            }

            if (hostInitialized_)
            {
                SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
            }
        }
    };
}

GPU_TEST_F(EventGamepad, BroadcastsConnectionsAndRoutesButtonsByFocus)
{
    std::vector<Event> firstEvents;
    std::vector<Event> secondEvents;
    auto second = fungl::Window::create();
    ASSERT_TRUE(second) << second.error().message;
    int count{};
    const WindowList windows{SDL_GetWindows(&count), SDL_free};
    ASSERT_TRUE(windows) << SDL_GetError();
    ASSERT_EQ(count, 2);
    const auto firstId = SDL_GetWindowID(windows[0]);
    const auto secondId = firstId == windowId_ ? SDL_GetWindowID(windows[1]) : firstId;
    ASSERT_NE(secondId, 0u) << SDL_GetError();

    window_->handleEvent(collect(firstEvents));
    second->handleEvent(collect(secondEvents));
    ASSERT_TRUE(attachGamepad()) << SDL_GetError();
    ASSERT_TRUE(window_->processEvents());
    ASSERT_TRUE(second->processEvents());
    ASSERT_NE(SDL_GetGamepadFromID(device_), nullptr);
    ASSERT_EQ(std::size(firstEvents), 1u);
    ASSERT_EQ(std::size(secondEvents), 1u);
    EXPECT_EQ(firstEvents[0].type, Event::Type::Connected);
    EXPECT_EQ(secondEvents[0].type, Event::Type::Connected);

    // Queue both focus changes before polling so routing has to respect event order.
    ASSERT_TRUE(focus(windowId_)) << SDL_GetError();
    SDL_Event button{};
    button.gbutton.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    button.gbutton.which = device_;
    button.gbutton.button = SDL_GAMEPAD_BUTTON_SOUTH;
    button.gbutton.down = true;
    ASSERT_TRUE(SDL_PushEvent(&button)) << SDL_GetError();
    ASSERT_TRUE(focus(secondId)) << SDL_GetError();
    button.gbutton.type = SDL_EVENT_GAMEPAD_BUTTON_UP;
    button.gbutton.down = false;
    ASSERT_TRUE(SDL_PushEvent(&button)) << SDL_GetError();
    ASSERT_TRUE(second->processEvents());
    ASSERT_TRUE(window_->processEvents());
    ASSERT_EQ(std::size(firstEvents), 2u);
    ASSERT_EQ(std::size(secondEvents), 2u);
    EXPECT_EQ(firstEvents[1].type, Event::Type::ButtonPressed);
    EXPECT_EQ(firstEvents[1].button, Event::Button::South);
    EXPECT_EQ(secondEvents[1].type, Event::Type::ButtonReleased);
    EXPECT_EQ(secondEvents[1].button, Event::Button::South);

    ASSERT_TRUE(SDL_DetachVirtualJoystick(device_)) << SDL_GetError();
    ASSERT_TRUE(window_->processEvents());
    ASSERT_TRUE(second->processEvents());
    EXPECT_EQ(SDL_GetGamepadFromID(device_), nullptr);
    EXPECT_EQ(firstEvents.back().type, Event::Type::Disconnected);
    EXPECT_EQ(secondEvents.back().type, Event::Type::Disconnected);
}

GPU_TEST_F(EventGamepad, FindsConnectedGamepadsAfterTheHostConsumedTheirEvents)
{
    hostInitialized_ = SDL_InitSubSystem(SDL_INIT_GAMEPAD);
    ASSERT_TRUE(hostInitialized_) << SDL_GetError();
    ASSERT_TRUE(attachGamepad()) << SDL_GetError();
    ASSERT_TRUE(window_->processEvents());
    window_->close();
    ASSERT_TRUE(SDL_WasInit(SDL_INIT_GAMEPAD));
    ASSERT_EQ(SDL_GetGamepadFromID(device_), nullptr);

    std::vector<Event> events;
    window_ = fungl::Window::create();
    ASSERT_TRUE(window_) << window_.error().message;
    window_->handleEvent(collect(events));
    ASSERT_TRUE(window_->processEvents());
    ASSERT_NE(SDL_GetGamepadFromID(device_), nullptr);
    ASSERT_EQ(std::size(events), 1u);
    EXPECT_EQ(events[0].type, Event::Type::Connected);
}

GPU_TEST_F(EventGamepad, NewWindowReceivesExistingConnections)
{
    ASSERT_TRUE(attachGamepad()) << SDL_GetError();
    ASSERT_TRUE(window_->processEvents());
    std::vector<Event> events;
    auto second = fungl::Window::create();
    ASSERT_TRUE(second) << second.error().message;
    second->handleEvent(collect(events));
    ASSERT_TRUE(second->processEvents());
    ASSERT_EQ(std::size(events), 1u);
    EXPECT_EQ(events[0].type, Event::Type::Connected);
}

GPU_TEST_F(EventGamepad, IgnoresInputWhileNoWindowHasFocus)
{
    std::vector<Event> events;
    window_->handleEvent(collect(events));
    ASSERT_TRUE(attachGamepad()) << SDL_GetError();
    ASSERT_TRUE(window_->processEvents());
    events.clear();

    ASSERT_TRUE(focus(windowId_)) << SDL_GetError();
    SDL_Event lost{};
    lost.window.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    lost.window.windowID = windowId_;
    ASSERT_TRUE(SDL_PushEvent(&lost)) << SDL_GetError();
    ASSERT_TRUE(pushAxis(SDL_GAMEPAD_AXIS_LEFTX, SDL_JOYSTICK_AXIS_MIN));
    ASSERT_TRUE(focus(windowId_)) << SDL_GetError();
    ASSERT_TRUE(pushAxis(SDL_GAMEPAD_AXIS_LEFTX, SDL_JOYSTICK_AXIS_MAX));
    ASSERT_TRUE(window_->processEvents());
    ASSERT_EQ(std::size(events), 1u);
    EXPECT_EQ(events[0].type, Event::Type::AxisMoved);
    EXPECT_FLOAT_EQ(events[0].value, 1.0f);
}

GPU_TEST_F(EventGamepad, NormalizesSignedSticksAndUnipolarTriggers)
{
    std::vector<Event> events;
    window_->handleEvent(collect(events));
    ASSERT_TRUE(attachGamepad()) << SDL_GetError();
    ASSERT_TRUE(window_->processEvents());
    events.clear();

    ASSERT_TRUE(focus(windowId_)) << SDL_GetError();
    ASSERT_TRUE(pushAxis(SDL_GAMEPAD_AXIS_LEFTX, SDL_JOYSTICK_AXIS_MIN));
    ASSERT_TRUE(pushAxis(SDL_GAMEPAD_AXIS_LEFTY, SDL_JOYSTICK_AXIS_MIN / 2));
    ASSERT_TRUE(pushAxis(SDL_GAMEPAD_AXIS_RIGHTX, 0));
    ASSERT_TRUE(pushAxis(SDL_GAMEPAD_AXIS_RIGHTY, SDL_JOYSTICK_AXIS_MAX));
    ASSERT_TRUE(pushAxis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, -1));
    ASSERT_TRUE(pushAxis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MAX));
    ASSERT_TRUE(window_->processEvents());

    using enum Event::Axis;
    constexpr std::array axes{LeftX, LeftY, RightX, RightY, LeftTrigger, RightTrigger};
    constexpr std::array values{-1.0f, -0.5f, 0.0f, 1.0f, 0.0f, 1.0f};
    ASSERT_EQ(std::size(events), std::size(axes));

    for (std::size_t i = 0; i < std::size(axes); ++i)
    {
        EXPECT_EQ(events[i].type, Event::Type::AxisMoved);
        EXPECT_EQ(events[i].axis, axes[i]);
        EXPECT_FLOAT_EQ(events[i].value, values[i]);
    }
}
