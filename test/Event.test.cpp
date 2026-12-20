#include "Test.h"

import std;
import fungl;

namespace
{
    class Event : public ::testing::Test
    {
    protected:
        std::expected<fungl::Window, fungl::Error> window_{fungl::Window::create()};

        auto SetUp() -> void override
        {
            ASSERT_TRUE(window_) << window_.error().message;
        }
    };
}

GPU_TEST_F(Event, MixedHandlersResumeWithUndeliveredInputAfterFailure)
{
    std::vector<int> order;
    window_->handleEvent(fungl::Overloaded{
        [&order](fungl::EventMouse event)
        {
            if (event.device == 42)
            {
                order.push_back(1);
            }
        },
        [this, &order, state = std::make_unique<int>(2)](fungl::EventKeyboard event) -> std::expected<void, fungl::Error>
        {
            if (event.device != 42)
            {
                return {};
            }

            order.push_back(*state);
            // This new event must wait behind the pending touch and gamepad events.
            window_->sendEvent(fungl::EventMouse{.device = 42});
            return std::unexpected{fungl::Error{fungl::ErrorCode::EventHandlerFailed, "keyboard failure"}};
        },
        [&order](fungl::EventTouch event)
        {
            if (event.device == 42)
            {
                order.push_back(3);
            }
        },
        [&order](fungl::EventGamepad event)
        {
            if (event.device == 42 && event.type == fungl::EventGamepad::Type::ButtonPressed)
            {
                order.push_back(4);
            }
        },
    });

    window_->sendEvent(fungl::EventMouse{.device = 42});
    window_->sendEvent(fungl::EventKeyboard{.device = 42});
    window_->sendEvent(fungl::EventTouch{.device = 42});
    window_->sendEvent(fungl::EventGamepad{.type = fungl::EventGamepad::Type::ButtonPressed, .device = 42});
    const auto result = window_->processEvents();
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().message, "keyboard failure");
    EXPECT_EQ(order, (std::vector{1, 2}));
    ASSERT_TRUE(window_->processEvents());
    EXPECT_EQ(order, (std::vector{1, 2, 3, 4, 1}));
}
