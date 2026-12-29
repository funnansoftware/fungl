#include <SDL3/SDL.h>

#include "Test.h"

import std;
import fungl;

#include "support/InputWindow.h"

namespace
{
    class EventTouch : public test::InputWindow
    {
    protected:
        static constexpr SDL_TouchID Device = 0x100000001;
        static constexpr SDL_FingerID Finger = 0x200000002;
    };
}

GPU_TEST_F(EventTouch, ScalesUnclampedCoordinatesAndPreservesIndependentFingers)
{
    const auto size = window().size();
    ASSERT_TRUE(size) << size.error().message;
    std::vector<fungl::EventTouch> events;
    std::optional<fungl::TouchState> duringMotion;
    window().handleEvent(
        [this, &events, &duringMotion](const fungl::EventTouch& event)
        {
            if (event.device == Device || event.finger == Finger + 1)
            {
                events.push_back(event);

                if (event.type == fungl::EventTouch::Type::Moved)
                {
                    duringMotion = window().input().touch(event.device, event.finger);
                }
            }
        });

    constexpr fungl::Point press{.x = 0.5F, .y = 0.25F};
    constexpr float pressure = 0.75F;
    constexpr fungl::Point motion{.x = -0.125F, .y = 1.125F};
    constexpr fungl::Point delta{.x = -0.625F, .y = 0.875F};
    SDL_Event touch{};
    touch.tfinger.type = SDL_EVENT_FINGER_DOWN;
    touch.tfinger.windowID = windowId();
    touch.tfinger.touchID = Device;
    touch.tfinger.fingerID = Finger;
    touch.tfinger.x = press.x;
    touch.tfinger.y = press.y;
    touch.tfinger.pressure = pressure;
    ASSERT_TRUE(SDL_PushEvent(&touch)) << SDL_GetError();
    touch.tfinger.fingerID = Finger + 1;
    ASSERT_TRUE(SDL_PushEvent(&touch)) << SDL_GetError();

    touch.tfinger.type = SDL_EVENT_FINGER_MOTION;
    touch.tfinger.x = motion.x;
    touch.tfinger.y = motion.y;
    touch.tfinger.dx = delta.x;
    touch.tfinger.dy = delta.y;
    ASSERT_TRUE(SDL_PushEvent(&touch)) << SDL_GetError();
    touch.tfinger.type = SDL_EVENT_FINGER_CANCELED;
    ASSERT_TRUE(SDL_PushEvent(&touch)) << SDL_GetError();
    touch.tfinger.type = SDL_EVENT_FINGER_UP;
    touch.tfinger.fingerID = Finger;
    ASSERT_TRUE(SDL_PushEvent(&touch)) << SDL_GetError();

    touch.tfinger.type = SDL_EVENT_FINGER_DOWN;
    touch.tfinger.touchID = SDL_MOUSE_TOUCHID;
    touch.tfinger.fingerID = Finger + 1;
    ASSERT_TRUE(SDL_PushEvent(&touch)) << SDL_GetError();
    const auto result = window().processEvents();
    ASSERT_TRUE(result) << result.error().message;

    using enum fungl::EventTouch::Type;
    const auto width = static_cast<float>(size->width);
    const auto height = static_cast<float>(size->height);
    ASSERT_EQ(std::size(events), 6U);
    const auto& firstPress = events.front();
    EXPECT_EQ(firstPress.type, Pressed);
    EXPECT_EQ(firstPress.device, Device);
    EXPECT_EQ(firstPress.finger, Finger);
    EXPECT_FLOAT_EQ(firstPress.position.x, width * press.x);
    EXPECT_FLOAT_EQ(firstPress.position.y, height * press.y);
    EXPECT_FLOAT_EQ(firstPress.pressure, pressure);
    EXPECT_FALSE(firstPress.synthetic);

    const auto& secondPress = events[1];
    EXPECT_EQ(secondPress.type, Pressed);
    EXPECT_EQ(secondPress.finger, Finger + 1);

    const auto& moved = events[2];
    EXPECT_EQ(moved.type, Moved);
    EXPECT_FLOAT_EQ(moved.position.x, width * motion.x);
    EXPECT_FLOAT_EQ(moved.position.y, height * motion.y);
    EXPECT_FLOAT_EQ(moved.delta.x, width * delta.x);
    EXPECT_FLOAT_EQ(moved.delta.y, height * delta.y);

    if (!duringMotion)
    {
        FAIL() << "Expected an active contact during the motion callback";
    }

    EXPECT_EQ(duringMotion->position, moved.position);
    EXPECT_EQ(duringMotion->delta, moved.delta);
    EXPECT_FLOAT_EQ(duringMotion->pressure, pressure);

    const auto& canceled = events[3];
    EXPECT_EQ(canceled.type, Canceled);
    EXPECT_EQ(canceled.finger, Finger + 1);

    const auto& released = events[4];
    EXPECT_EQ(released.type, Released);
    EXPECT_EQ(released.finger, Finger);
    EXPECT_TRUE(events.back().synthetic);
    EXPECT_FALSE(window().input().touch(Device, Finger));
    EXPECT_FALSE(window().input().touch(Device, Finger + 1));
    const auto emulated = window().input().touch(events.back().device, events.back().finger);

    if (!emulated)
    {
        FAIL() << "Expected an active contact from the emulated touch";
    }

    EXPECT_TRUE(emulated->synthetic);
}
