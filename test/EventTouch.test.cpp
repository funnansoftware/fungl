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
        static constexpr SDL_TouchID device = 0x100000001;
        static constexpr SDL_FingerID finger = 0x200000002;
    };
}

GPU_TEST_F(EventTouch, ScalesUnclampedCoordinatesAndPreservesIndependentFingers)
{
    const auto size = window_->size();
    ASSERT_TRUE(size) << size.error().message;
    std::vector<fungl::EventTouch> events;
    window_->handleEvent(
        [&events](const fungl::EventTouch& event)
        {
            if (event.device == device || event.finger == finger + 1)
            {
                events.push_back(event);
            }
        });

    SDL_Event touch{};
    touch.tfinger.type = SDL_EVENT_FINGER_DOWN;
    touch.tfinger.windowID = windowId_;
    touch.tfinger.touchID = device;
    touch.tfinger.fingerID = finger;
    touch.tfinger.x = 0.5f;
    touch.tfinger.y = 0.25f;
    touch.tfinger.pressure = 0.75f;
    ASSERT_TRUE(SDL_PushEvent(&touch)) << SDL_GetError();
    touch.tfinger.fingerID = finger + 1;
    ASSERT_TRUE(SDL_PushEvent(&touch)) << SDL_GetError();

    touch.tfinger.type = SDL_EVENT_FINGER_MOTION;
    touch.tfinger.x = -0.125f;
    touch.tfinger.y = 1.125f;
    touch.tfinger.dx = -0.625f;
    touch.tfinger.dy = 0.875f;
    ASSERT_TRUE(SDL_PushEvent(&touch)) << SDL_GetError();
    touch.tfinger.type = SDL_EVENT_FINGER_CANCELED;
    ASSERT_TRUE(SDL_PushEvent(&touch)) << SDL_GetError();
    touch.tfinger.type = SDL_EVENT_FINGER_UP;
    touch.tfinger.fingerID = finger;
    ASSERT_TRUE(SDL_PushEvent(&touch)) << SDL_GetError();

    touch.tfinger.type = SDL_EVENT_FINGER_DOWN;
    touch.tfinger.touchID = SDL_MOUSE_TOUCHID;
    touch.tfinger.fingerID = finger + 1;
    ASSERT_TRUE(SDL_PushEvent(&touch)) << SDL_GetError();
    const auto result = window_->processEvents();
    ASSERT_TRUE(result) << result.error().message;

    using enum fungl::EventTouch::Type;
    const float width = static_cast<float>(size->width);
    const float height = static_cast<float>(size->height);
    ASSERT_EQ(std::size(events), 6u);
    EXPECT_EQ(events[0].type, Pressed);
    EXPECT_EQ(events[0].device, device);
    EXPECT_EQ(events[0].finger, finger);
    EXPECT_FLOAT_EQ(events[0].position.x, width * 0.5f);
    EXPECT_FLOAT_EQ(events[0].position.y, height * 0.25f);
    EXPECT_FLOAT_EQ(events[0].pressure, 0.75f);
    EXPECT_FALSE(events[0].synthetic);
    EXPECT_EQ(events[1].type, Pressed);
    EXPECT_EQ(events[1].finger, finger + 1);
    EXPECT_EQ(events[2].type, Moved);
    EXPECT_FLOAT_EQ(events[2].position.x, width * -0.125f);
    EXPECT_FLOAT_EQ(events[2].position.y, height * 1.125f);
    EXPECT_FLOAT_EQ(events[2].delta.x, width * -0.625f);
    EXPECT_FLOAT_EQ(events[2].delta.y, height * 0.875f);
    EXPECT_EQ(events[3].type, Canceled);
    EXPECT_EQ(events[3].finger, finger + 1);
    EXPECT_EQ(events[4].type, Released);
    EXPECT_EQ(events[4].finger, finger);
    EXPECT_TRUE(events[5].synthetic);
}
