#include "Test.h"

import std;
import fungl;

namespace
{
    template <typename... F>
    concept CanRegister = requires(fungl::Window& window, F&&... handlers) { window.handleEvent(std::forward<F>(handlers)...); };

    using Mouse = decltype([](const fungl::EventMouse&) {});
    using Keyboard = decltype([](fungl::EventKeyboard) {});
    static_assert(CanRegister<Mouse&, Keyboard>);
    static_assert(CanRegister<Mouse, decltype([](const auto&) {})>);
    static_assert(!CanRegister<>);
    static_assert(!CanRegister<Mouse, std::nullptr_t>);
    static_assert(!CanRegister<Mouse, decltype([](int) {})>);
    static_assert(!CanRegister<Mouse, decltype([](fungl::EventTouch) { return false; })>);
    static_assert(!CanRegister<Mouse, Mouse&, Keyboard>);
    static_assert(!CanRegister<Mouse, decltype([](const fungl::EventMouse&) {}), Keyboard>);

    class Event : public ::testing::Test
    {
    protected:
        static constexpr std::uint32_t Device = 42;

        auto SetUp() -> void override
        {
            ASSERT_TRUE(window_) << window_.error().message;
        }

        auto installHandlers(std::vector<int>& order) -> void
        {
            window_->handleEvent(
                [&order](fungl::EventMouse event)
                {
                    if (event.device == Device)
                    {
                        order.push_back(1);
                    }
                },
                [this, &order, state = std::make_unique<int>(2)](fungl::EventKeyboard event) -> std::expected<void, fungl::Error>
                {
                    if (event.device != Device)
                    {
                        return {};
                    }

                    order.push_back(*state);
                    // This new event must wait behind the pending touch and gamepad events.
                    window_->sendEvent(fungl::EventMouse{.device = Device});
                    return std::unexpected{fungl::Error{.code = fungl::ErrorCode::EventHandlerFailed, .message = "keyboard failure"}};
                },
                [&order](fungl::EventTouch event)
                {
                    if (event.device == Device)
                    {
                        order.push_back(3);
                    }
                },
                [&order](fungl::EventGamepad event)
                {
                    if (event.device == Device && event.type == fungl::EventGamepad::Type::ButtonPressed)
                    {
                        order.push_back(4);
                    }
                });
        }

        [[nodiscard]] auto window() -> fungl::Window&
        {
            return *window_;
        }

    private:
        std::expected<fungl::Window, fungl::Error> window_{fungl::Window::create()};
    };
}

GPU_TEST_F(Event, MixedHandlersResumeWithUndeliveredInputAfterFailure)
{
    std::vector<int> order;
    installHandlers(order);

    window().sendEvent(fungl::EventMouse{.device = Device});
    window().sendEvent(fungl::EventKeyboard{.device = Device});
    window().sendEvent(fungl::EventTouch{.device = Device});
    window().sendEvent(fungl::EventGamepad{.type = fungl::EventGamepad::Type::ButtonPressed, .device = Device});
    const auto result = window().processEvents();
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().message, "keyboard failure");
    EXPECT_EQ(order, (std::vector{1, 2}));
    ASSERT_TRUE(window().processEvents());
    EXPECT_EQ(order, (std::vector{1, 2, 3, 4, 1}));
}

GPU_TEST_F(Event, VariadicHandlersReplaceAnExplicitVisitorAndPreserveDefaultClose)
{
    int presses{};
    const auto onKey = [&presses](const fungl::EventKeyboard& event)
    {
        if (event.device == Device)
        {
            ++presses;
        }
    };

    window().handleEvent(fungl::Overloaded{onKey, [](fungl::EventWindow) {}});
    window().sendEvent(fungl::EventKeyboard{.device = Device});
    window().sendEvent(fungl::EventWindow{.type = fungl::EventWindow::Type::Closed});
    ASSERT_TRUE(window().processEvents());
    ASSERT_TRUE(window().isOpen());

    window().handleEvent(onKey, [](fungl::EventMouse) {});
    window().sendEvent(fungl::EventKeyboard{.device = Device});
    window().sendEvent(fungl::EventWindow{.type = fungl::EventWindow::Type::Closed});
    ASSERT_TRUE(window().processEvents());
    EXPECT_EQ(presses, 2);
    EXPECT_FALSE(window().isOpen());
}

GPU_TEST_F(Event, SpecificHandlerWinsOverFallbackUntilRegistrationIsCleared)
{
    std::vector<int> order;
    window().handleEvent(
        [&order](const fungl::Event& event)
        {
            if (const auto* key = std::get_if<fungl::EventKeyboard>(&event); key && key->device == Device)
            {
                order.push_back(2);
            }
        },
        [&order](const fungl::EventMouse& event)
        {
            if (event.device == Device)
            {
                order.push_back(1);
            }
        });
    window().sendEvent(fungl::EventMouse{.device = Device});
    window().sendEvent(fungl::EventKeyboard{.device = Device});
    ASSERT_TRUE(window().processEvents());
    EXPECT_EQ(order, (std::vector{1, 2}));

    window().handleEvent(nullptr);
    window().sendEvent(fungl::EventMouse{.device = Device});
    window().sendEvent(fungl::EventKeyboard{.device = Device});
    ASSERT_TRUE(window().processEvents());
    EXPECT_EQ(order, (std::vector{1, 2}));
}

GPU_TEST_F(Event, EmptyCallbackClearsTheWholeRegistration)
{
    const std::function<void(fungl::EventWindow)> onWindow = [](fungl::EventWindow) {};
    const std::function<void(fungl::EventTouch)> empty;
    window().handleEvent(onWindow);
    window().handleEvent(onWindow, empty);
    window().sendEvent(fungl::EventWindow{.type = fungl::EventWindow::Type::Closed});
    ASSERT_TRUE(window().processEvents());
    EXPECT_FALSE(window().isOpen());
}
