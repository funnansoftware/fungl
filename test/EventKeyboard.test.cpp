#include <SDL3/SDL.h>

#include "Test.h"

import std;
import fungl;

#include "support/InputWindow.h"

namespace
{
    class EventKeyboard : public test::InputWindow
    {
    protected:
        static constexpr SDL_KeyboardID Keyboard = 42;

        [[nodiscard]] auto events() const -> const std::vector<fungl::EventKeyboard>&
        {
            return events_;
        }

        [[nodiscard]] auto press(SDL_Scancode scancode) const -> SDL_Event
        {
            SDL_Event event{};
            event.key.type = SDL_EVENT_KEY_DOWN;
            event.key.windowID = windowId();
            event.key.which = Keyboard;
            event.key.scancode = scancode;
            event.key.down = true;
            return event;
        }

        auto SetUp() -> void override
        {
            ASSERT_NO_FATAL_FAILURE(test::InputWindow::SetUp());
            window().handleEvent(
                [this](const fungl::EventKeyboard& event)
                {
                    if (event.device == Keyboard)
                    {
                        events_.push_back(event);
                    }
                });
        }

    private:
        std::vector<fungl::EventKeyboard> events_;
    };
}

GPU_TEST_F(EventKeyboard, PreservesPhysicalKeysRepeatAndModifierSnapshots)
{
    using Type = fungl::EventKeyboard::Type;
    auto event = press(SDL_SCANCODE_A);
    event.key.key = SDLK_Q; // A different layout maps the physical A position to Q.
    event.key.mod = SDL_KMOD_RSHIFT | SDL_KMOD_LCTRL | SDL_KMOD_CAPS;
    ASSERT_TRUE(SDL_PushEvent(&event)) << SDL_GetError();

    event.key.repeat = true;
    event.key.mod = SDL_KMOD_RALT | SDL_KMOD_LGUI | SDL_KMOD_MODE | SDL_KMOD_NUM | SDL_KMOD_SCROLL;
    ASSERT_TRUE(SDL_PushEvent(&event)) << SDL_GetError();

    event.key.type = SDL_EVENT_KEY_UP;
    event.key.down = false;
    event.key.repeat = false;
    event.key.mod = SDL_KMOD_NONE;
    ASSERT_TRUE(SDL_PushEvent(&event)) << SDL_GetError();

    const auto result = window().processEvents();
    ASSERT_TRUE(result) << result.error().message;
    ASSERT_EQ(std::size(events()), 3U);

    for (const auto& key : events())
    {
        EXPECT_EQ(key.key, fungl::EventKeyboard::Key::A);
    }

    const auto& pressed = events().front();
    EXPECT_EQ(pressed.type, Type::Pressed);
    EXPECT_FALSE(pressed.repeat);
    EXPECT_TRUE(pressed.shift);
    EXPECT_TRUE(pressed.control);
    EXPECT_TRUE(pressed.capsLock);
    EXPECT_FALSE(pressed.alt);

    const auto& repeated = events().at(1);
    EXPECT_EQ(repeated.type, Type::Pressed);
    EXPECT_TRUE(repeated.repeat);
    EXPECT_FALSE(repeated.shift);
    EXPECT_FALSE(repeated.control);
    EXPECT_TRUE(repeated.alt);
    EXPECT_TRUE(repeated.super);
    EXPECT_TRUE(repeated.altGr);
    EXPECT_TRUE(repeated.numLock);
    EXPECT_TRUE(repeated.scrollLock);

    const auto& released = events().back();
    EXPECT_EQ(released.type, Type::Released);
    EXPECT_FALSE(released.repeat);
    EXPECT_FALSE(released.alt);
    EXPECT_FALSE(released.super);
}

GPU_TEST_F(EventKeyboard, DistinguishesNavigationFunctionAndKeypadKeys)
{
    using Key = fungl::EventKeyboard::Key;
    constexpr std::array keys{
        std::pair{SDL_SCANCODE_LEFT, Key::Left},          std::pair{SDL_SCANCODE_F24, Key::F24},
        std::pair{SDL_SCANCODE_0, Key::Digit0},           std::pair{SDL_SCANCODE_KP_0, Key::Numpad0},
        std::pair{SDL_SCANCODE_RCTRL, Key::RightControl}, std::pair{SDL_SCANCODE_UNKNOWN, Key::Unknown},
    };

    for (const auto& key : keys)
    {
        auto event = press(key.first);
        ASSERT_TRUE(SDL_PushEvent(&event)) << SDL_GetError();
    }

    const auto result = window().processEvents();
    ASSERT_TRUE(result) << result.error().message;
    ASSERT_EQ(std::size(events()), std::size(keys));

    for (std::size_t i = 0; i < std::size(keys); ++i)
    {
        EXPECT_EQ(events().at(i).key, keys.at(i).second);
    }
}
