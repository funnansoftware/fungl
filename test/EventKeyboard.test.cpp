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
        static constexpr SDL_KeyboardID keyboard = 42;
        std::vector<fungl::EventKeyboard> events_;

        [[nodiscard]] auto press(SDL_Scancode scancode) const -> SDL_Event
        {
            SDL_Event event{};
            event.key.type = SDL_EVENT_KEY_DOWN;
            event.key.windowID = windowId_;
            event.key.which = keyboard;
            event.key.scancode = scancode;
            event.key.down = true;
            return event;
        }

    private:
        auto SetUp() -> void override
        {
            ASSERT_NO_FATAL_FAILURE(test::InputWindow::SetUp());
            window_->handleEvent(
                [this](const fungl::EventKeyboard& event)
                {
                    if (event.device == keyboard)
                    {
                        events_.push_back(event);
                    }
                });
        }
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

    const auto result = window_->processEvents();
    ASSERT_TRUE(result) << result.error().message;
    ASSERT_EQ(std::size(events_), 3u);

    for (const auto& key : events_)
    {
        EXPECT_EQ(key.key, fungl::EventKeyboard::Key::A);
    }

    EXPECT_EQ(events_[0].type, Type::Pressed);
    EXPECT_FALSE(events_[0].repeat);
    EXPECT_TRUE(events_[0].shift);
    EXPECT_TRUE(events_[0].control);
    EXPECT_TRUE(events_[0].capsLock);
    EXPECT_FALSE(events_[0].alt);

    EXPECT_EQ(events_[1].type, Type::Pressed);
    EXPECT_TRUE(events_[1].repeat);
    EXPECT_FALSE(events_[1].shift);
    EXPECT_FALSE(events_[1].control);
    EXPECT_TRUE(events_[1].alt);
    EXPECT_TRUE(events_[1].super);
    EXPECT_TRUE(events_[1].altGr);
    EXPECT_TRUE(events_[1].numLock);
    EXPECT_TRUE(events_[1].scrollLock);

    EXPECT_EQ(events_[2].type, Type::Released);
    EXPECT_FALSE(events_[2].repeat);
    EXPECT_FALSE(events_[2].alt);
    EXPECT_FALSE(events_[2].super);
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

    const auto result = window_->processEvents();
    ASSERT_TRUE(result) << result.error().message;
    ASSERT_EQ(std::size(events_), std::size(keys));

    for (std::size_t i = 0; i < std::size(keys); ++i)
    {
        EXPECT_EQ(events_[i].key, keys[i].second);
    }
}
