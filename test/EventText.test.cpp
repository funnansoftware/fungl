#include <SDL3/SDL.h>

#include "Test.h"

import std;
import fungl;

#include "support/InputWindow.h"

namespace
{
    class EventText : public test::InputWindow
    {
    protected:
        static constexpr SDL_KeyboardID Keyboard = 42;

        // The literal outlives the queued event, which only borrows the bytes.
        static auto pushText(SDL_WindowID id, const char* text) -> void
        {
            SDL_Event event{};
            event.text.type = SDL_EVENT_TEXT_INPUT;
            event.text.windowID = id;
            event.text.text = text;
            ASSERT_TRUE(SDL_PushEvent(&event)) << SDL_GetError();
        }

        static auto pushKey(SDL_WindowID id) -> void
        {
            SDL_Event event{};
            event.key.type = SDL_EVENT_KEY_DOWN;
            event.key.windowID = id;
            event.key.which = Keyboard;
            event.key.scancode = SDL_SCANCODE_A;
            event.key.key = SDLK_A;
            event.key.down = true;
            ASSERT_TRUE(SDL_PushEvent(&event)) << SDL_GetError();
        }

        static auto record(fungl::Window& window, std::vector<std::string>& received) -> void
        {
            window.handleEvent([&received](const fungl::EventText& event) { received.push_back(event.text); },
                               [&received](const fungl::EventKeyboard& event)
                               {
                                   if (event.device == Keyboard)
                                   {
                                       received.emplace_back("key");
                                   }
                               });
        }
    };
}

GPU_TEST_F(EventText, TogglesTextInput)
{
    auto* const handle = SDL_GetWindowFromID(windowId());
    ASSERT_NE(handle, nullptr);
    EXPECT_FALSE(SDL_TextInputActive(handle));
    EXPECT_TRUE(window().setTextInput(true));
    EXPECT_TRUE(SDL_TextInputActive(handle));
    EXPECT_TRUE(window().setTextInput(false));
    EXPECT_FALSE(SDL_TextInputActive(handle));
}

GPU_TEST_F(EventText, DeliversTextAndKeysInArrivalOrder)
{
    std::vector<std::string> received;
    record(window(), received);
    ASSERT_TRUE(window().setTextInput(true));
    ASSERT_NO_FATAL_FAILURE(pushText(windowId(), "first"));
    ASSERT_NO_FATAL_FAILURE(pushKey(windowId()));
    ASSERT_NO_FATAL_FAILURE(pushText(windowId(), "\xC3\xA9"));

    const auto result = window().processEvents();
    ASSERT_TRUE(result) << result.error().message;
    EXPECT_EQ(received, (std::vector<std::string>{"first", "key", "\xC3\xA9"}));
}

GPU_TEST_F(EventText, RoutesTextToTheOwningWindow)
{
    std::vector<std::string> received;
    std::vector<std::string> otherReceived;
    record(window(), received);

    auto other = fungl::Window::create();
    ASSERT_TRUE(other) << other.error().message;
    record(*other, otherReceived);

    int count{};
    const WindowList windows{SDL_GetWindows(&count), SDL_free};
    ASSERT_TRUE(windows) << SDL_GetError();
    ASSERT_EQ(count, 2);
    const std::span handles{windows.get(), 2};
    const auto first = SDL_GetWindowID(handles.front());
    const auto otherId = first == windowId() ? SDL_GetWindowID(handles.back()) : first;

    ASSERT_NO_FATAL_FAILURE(pushText(otherId, "elsewhere"));
    ASSERT_TRUE(window().processEvents());
    EXPECT_TRUE(std::empty(received));
    ASSERT_TRUE(other->processEvents());
    EXPECT_EQ(otherReceived, (std::vector<std::string>{"elsewhere"}));
}

GPU_TEST_F(EventText, DeliversSentEventsOnTheNextPoll)
{
    std::vector<std::string> received;
    record(window(), received);
    window().sendEvent(fungl::EventText{.text = "queued"});
    EXPECT_TRUE(std::empty(received));
    ASSERT_TRUE(window().processEvents());
    EXPECT_EQ(received, (std::vector<std::string>{"queued"}));
}

GPU_TEST_F(EventText, IsIgnoredByHandlersWithoutATextCallback)
{
    int keys{};
    window().handleEvent([&keys](const fungl::EventKeyboard&) { ++keys; }, [](const fungl::EventMouse&) {});
    window().sendEvent(fungl::EventText{.text = "ignored"});
    ASSERT_TRUE(window().processEvents());
    EXPECT_EQ(keys, 0);
    EXPECT_TRUE(window().isOpen());
}
