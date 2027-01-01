#include <SDL3/SDL.h>

#include "Test.h"

import std;
import fungl;

#include "support/InputWindow.h"

namespace
{
    class EventMouse : public test::InputWindow
    {
    protected:
        static constexpr SDL_MouseID Device = 0x12345678;
        static constexpr fungl::Point MotionPosition{.x = 18.5F, .y = 8};
        static constexpr fungl::Point MotionDelta{.x = -2, .y = 0.5F};
        static constexpr fungl::Point ClickPosition{.x = 12, .y = 9.5F};
        static constexpr fungl::Point WheelPosition{.x = 50, .y = 25};
        static constexpr fungl::Point WheelDelta{.x = 0.5F, .y = -1.25F};

        [[nodiscard]] auto pushMotionAndClick() const -> bool
        {
            SDL_Event event{};
            event.motion.type = SDL_EVENT_MOUSE_MOTION;
            event.motion.windowID = windowId();
            event.motion.which = Device;
            event.motion.x = MotionPosition.x;
            event.motion.y = MotionPosition.y;
            event.motion.xrel = MotionDelta.x;
            event.motion.yrel = MotionDelta.y;

            if (!SDL_PushEvent(&event))
            {
                return false;
            }

            event = {};
            event.button.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
            event.button.windowID = windowId();
            event.button.which = SDL_TOUCH_MOUSEID;
            event.button.button = SDL_BUTTON_LEFT;
            event.button.down = true;
            event.button.clicks = 2;
            event.button.x = ClickPosition.x;
            event.button.y = ClickPosition.y;

            if (!SDL_PushEvent(&event))
            {
                return false;
            }

            event.button.type = SDL_EVENT_MOUSE_BUTTON_UP;
            event.button.down = false;
            return SDL_PushEvent(&event);
        }

        [[nodiscard]] auto pushPenContact() const -> bool
        {
            SDL_Event click{};
            click.button.windowID = windowId();
            click.button.which = SDL_PEN_MOUSEID;
            click.button.button = SDL_BUTTON_LEFT;
            SDL_Event contact{};
            contact.tfinger.windowID = windowId();
            contact.tfinger.touchID = SDL_PEN_TOUCHID;
            contact.tfinger.fingerID = 1;

            for (const bool down : {true, false})
            {
                click.button.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
                click.button.down = down;
                contact.tfinger.type = down ? SDL_EVENT_FINGER_DOWN : SDL_EVENT_FINGER_UP;

                if (!SDL_PushEvent(&click) || !SDL_PushEvent(&contact))
                {
                    return false;
                }
            }

            return true;
        }

        [[nodiscard]] auto pushWheelAndWindowTransitions() const -> bool
        {
            SDL_Event event{};
            event.wheel.type = SDL_EVENT_MOUSE_WHEEL;
            event.wheel.windowID = windowId();
            event.wheel.which = Device;
            event.wheel.x = WheelDelta.x;
            event.wheel.y = WheelDelta.y;
            event.wheel.direction = SDL_MOUSEWHEEL_FLIPPED;
            event.wheel.mouse_x = WheelPosition.x;
            event.wheel.mouse_y = WheelPosition.y;

            if (!SDL_PushEvent(&event))
            {
                return false;
            }

            event = {};
            event.window.type = SDL_EVENT_WINDOW_MOUSE_LEAVE;
            event.window.windowID = windowId();

            if (!SDL_PushEvent(&event))
            {
                return false;
            }

            event.window.type = SDL_EVENT_WINDOW_MOUSE_ENTER;
            return SDL_PushEvent(&event);
        }

        static auto expectMotion(const fungl::EventMouse& motion) -> void
        {
            EXPECT_EQ(motion.type, fungl::EventMouse::Type::Moved);
            EXPECT_FLOAT_EQ(motion.position.x, MotionPosition.x);
            EXPECT_FLOAT_EQ(motion.position.y, MotionPosition.y);
            EXPECT_FLOAT_EQ(motion.delta.x, MotionDelta.x);
            EXPECT_FLOAT_EQ(motion.delta.y, MotionDelta.y);
            EXPECT_FALSE(motion.synthetic);
        }

        static auto expectPress(const fungl::EventMouse& press) -> void
        {
            EXPECT_EQ(press.type, fungl::EventMouse::Type::ButtonPressed);
            EXPECT_EQ(press.button, fungl::EventMouse::Button::Left);
            EXPECT_EQ(press.clicks, 2);
            EXPECT_FLOAT_EQ(press.position.x, ClickPosition.x);
            EXPECT_FLOAT_EQ(press.position.y, ClickPosition.y);
            EXPECT_TRUE(press.synthetic);
        }

        static auto expectFlippedWheel(const fungl::EventMouse& wheel) -> void
        {
            EXPECT_EQ(wheel.type, fungl::EventMouse::Type::WheelScrolled);
            EXPECT_EQ(wheel.device, Device);
            EXPECT_FLOAT_EQ(wheel.position.x, WheelPosition.x);
            EXPECT_FLOAT_EQ(wheel.position.y, WheelPosition.y);
            EXPECT_FLOAT_EQ(wheel.delta.x, -WheelDelta.x);
            EXPECT_FLOAT_EQ(wheel.delta.y, -WheelDelta.y);
        }

        static auto expectSequence(const std::vector<fungl::EventMouse>& events) -> void
        {
            ASSERT_GE(std::size(events), 6U);
            expectMotion(events.front());
            expectPress(events[1]);
            EXPECT_EQ(events[2].type, fungl::EventMouse::Type::ButtonReleased);
            EXPECT_EQ(events[2].button, fungl::EventMouse::Button::Left);
            expectFlippedWheel(events[3]);
            EXPECT_EQ(events[4].type, fungl::EventMouse::Type::Left);
            EXPECT_EQ(events[5].type, fungl::EventMouse::Type::Entered);
        }
    };
}

GPU_TEST_F(EventMouse, PreservesMotionButtonsWheelAndWindowTransitionsInOrder)
{
    std::vector<fungl::EventMouse> events;
    window().handleEvent(
        [&events](const fungl::EventMouse& event)
        {
            // Ignore mouse events generated by opening the window before the injected motion.
            if (event.device == Device || !std::empty(events))
            {
                events.push_back(event);
            }
        });

    ASSERT_TRUE(pushMotionAndClick()) << SDL_GetError();
    ASSERT_TRUE(pushWheelAndWindowTransitions()) << SDL_GetError();
    const auto result = window().processEvents();
    ASSERT_TRUE(result) << result.error().message;

    expectSequence(events);
}

GPU_TEST_F(EventMouse, PreservesThePenMouseSequenceAndMarksItsTouchDuplicate)
{
    using Mouse = fungl::EventMouse::Type;
    using Touch = fungl::EventTouch::Type;
    std::vector<std::pair<Mouse, bool>> mouse;
    std::vector<std::pair<Touch, bool>> touch;
    window().handleEvent(
        [&mouse](const fungl::EventMouse& event)
        {
            if (event.device == SDL_PEN_MOUSEID)
            {
                mouse.emplace_back(event.type, event.synthetic);
            }
        },
        [&touch](const fungl::EventTouch& event)
        {
            if (event.device == SDL_PEN_TOUCHID)
            {
                touch.emplace_back(event.type, event.synthetic);
            }
        });

    ASSERT_TRUE(pushPenContact()) << SDL_GetError();
    const auto result = window().processEvents();
    ASSERT_TRUE(result) << result.error().message;
    EXPECT_EQ(mouse, (std::vector{std::pair{Mouse::ButtonPressed, false}, std::pair{Mouse::ButtonReleased, false}}));
    EXPECT_EQ(touch, (std::vector{std::pair{Touch::Pressed, true}, std::pair{Touch::Released, true}}));
}
