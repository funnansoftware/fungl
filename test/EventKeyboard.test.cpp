#include <SDL3/SDL.h>

#include "Test.h"

import std;
import fungl;

#include "support/InputWindow.h"

namespace
{
    using Modifiers = fungl::EventKeyboard::Modifiers;
    using Flags = fungl::EnumFlags<Modifiers>;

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

UNIT_TEST(EventKeyboard, ChecksShortcutModifiersIndependently)
{
    using enum Modifiers;
    fungl::EventKeyboard key{};
    EXPECT_TRUE(std::empty(key.modifiers));

    key.modifiers.set({Control, Shift});
    EXPECT_TRUE(key.modifiers.test({Control, Super}, fungl::FlagMatch::Any));
    EXPECT_FALSE(key.modifiers.test({Alt, AltGr}, fungl::FlagMatch::Any));

    key.modifiers.set(AltGr);
    EXPECT_TRUE(key.modifiers.test({Alt, AltGr}, fungl::FlagMatch::Any));
}

GPU_TEST_F(EventKeyboard, PreservesPhysicalKeysRepeatAndModifierSnapshots)
{
    using Type = fungl::EventKeyboard::Type;
    using enum Modifiers;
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
        EXPECT_EQ(key.character, U'q');
    }

    const auto& pressed = events().front();
    EXPECT_EQ(pressed.type, Type::Pressed);
    EXPECT_EQ(pressed.shortcutLabel(), "Ctrl+Shift+Q");
    EXPECT_FALSE(pressed.repeat);
    EXPECT_EQ(pressed.modifiers, (Flags{Shift, Control, CapsLock}));

    const auto& repeated = events()[1];
    EXPECT_EQ(repeated.type, Type::Pressed);
    EXPECT_TRUE(repeated.repeat);
    EXPECT_EQ(repeated.modifiers, (Flags{Alt, Super, AltGr, NumLock, ScrollLock}));

    const auto& released = events().back();
    EXPECT_EQ(released.type, Type::Released);
    EXPECT_FALSE(released.repeat);
    EXPECT_TRUE(std::empty(released.modifiers));
    EXPECT_EQ(released.shortcutLabel(), "Q");
}

GPU_TEST_F(EventKeyboard, ReportsEachModifierIndependently)
{
    using enum Modifiers;
    using Mapping = std::pair<SDL_Keymod, Modifiers>;
    constexpr std::array modifiers{
        Mapping{SDL_KMOD_LSHIFT, Shift},  Mapping{SDL_KMOD_RSHIFT, Shift}, Mapping{SDL_KMOD_LCTRL, Control},     Mapping{SDL_KMOD_RCTRL, Control},
        Mapping{SDL_KMOD_LALT, Alt},      Mapping{SDL_KMOD_RALT, Alt},     Mapping{SDL_KMOD_LGUI, Super},        Mapping{SDL_KMOD_RGUI, Super},
        Mapping{SDL_KMOD_CAPS, CapsLock}, Mapping{SDL_KMOD_NUM, NumLock},  Mapping{SDL_KMOD_SCROLL, ScrollLock}, Mapping{SDL_KMOD_MODE, AltGr},
    };

    for (const auto& modifier : modifiers)
    {
        auto event = press(SDL_SCANCODE_A);
        event.key.mod = modifier.first;
        ASSERT_TRUE(SDL_PushEvent(&event)) << SDL_GetError();
    }

    const auto result = window().processEvents();
    ASSERT_TRUE(result) << result.error().message;
    ASSERT_EQ(std::size(events()), std::size(modifiers));

    for (auto&& [event, modifier] : std::views::zip(events(), modifiers))
    {
        EXPECT_EQ(event.modifiers, modifier.second);
    }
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

    for (auto&& [event, key] : std::views::zip(events(), keys))
    {
        EXPECT_EQ(event.key, key.second);
    }
}

GPU_TEST_F(EventKeyboard, LeavesTheCharacterEmptyWithoutAKeycode)
{
    auto event = press(SDL_SCANCODE_A);
    ASSERT_TRUE(SDL_PushEvent(&event)) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());
    ASSERT_EQ(std::size(events()), 1U);
    EXPECT_EQ(events().front().character, U'\0');
}

GPU_TEST_F(EventKeyboard, ReportsTheCharacterOfTheKeycode)
{
    constexpr SDL_Keycode eAcute = 0xE9;
    constexpr std::array keys{
        std::pair{SDL_Keycode{SDLK_V}, U'v'},          std::pair{SDL_Keycode{SDLK_SPACE}, U' '},     std::pair{eAcute, U'\u00e9'},
        std::pair{SDL_Keycode{SDLK_F2}, U'\0'},        std::pair{SDL_Keycode{SDLK_LEFT}, U'\0'},     std::pair{SDL_Keycode{SDLK_RETURN}, U'\0'},
        std::pair{SDL_Keycode{SDLK_BACKSPACE}, U'\0'}, std::pair{SDL_Keycode{SDLK_TAB}, U'\0'},      std::pair{SDL_Keycode{SDLK_DELETE}, U'\0'},
        std::pair{SDL_Keycode{SDLK_ESCAPE}, U'\0'},    std::pair{SDL_Keycode{SDLK_KP_ENTER}, U'\0'},
    };

    for (const auto& key : keys)
    {
        auto event = press(SDL_SCANCODE_A);
        event.key.key = key.first;
        ASSERT_TRUE(SDL_PushEvent(&event)) << SDL_GetError();
    }

    const auto result = window().processEvents();
    ASSERT_TRUE(result) << result.error().message;
    ASSERT_EQ(std::size(events()), std::size(keys));

    for (auto&& [event, key] : std::views::zip(events(), keys))
    {
        EXPECT_EQ(event.character, key.second);
    }
}
