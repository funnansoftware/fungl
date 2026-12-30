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

        struct Editing
        {
            const char* text;
            int start{};
            int length{};
        };

        // The literal outlives the queued event, which only borrows the bytes.
        static auto pushText(SDL_WindowID id, const char* text) -> void
        {
            SDL_Event event{};
            event.text.type = SDL_EVENT_TEXT_INPUT;
            event.text.windowID = id;
            event.text.text = text;
            ASSERT_TRUE(SDL_PushEvent(&event)) << SDL_GetError();
        }

        static auto pushEditing(SDL_WindowID id, Editing edit) -> void
        {
            SDL_Event event{};
            event.edit.type = SDL_EVENT_TEXT_EDITING;
            event.edit.windowID = id;
            event.edit.text = edit.text;
            event.edit.start = edit.start;
            event.edit.length = edit.length;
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
                               [&received](const fungl::EventTextEditing& event) { received.push_back("edit:" + event.text); },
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

GPU_TEST_F(EventText, SetsAndClearsTheCandidateAreaInWindowUnits)
{
    constexpr fungl::Viewport area{.position = {.x = 12.5F, .y = 40.25F}, .size = {.width = 60, .height = 22}};
    constexpr SDL_Rect rounded{.x = 13, .y = 40, .w = area.size.width, .h = area.size.height};
    constexpr int offset = 24;
    ASSERT_TRUE(window().setTextInputArea(area, offset));
    ASSERT_TRUE(window().setTextInput(true));
    expectTextInputArea(rounded, offset);
    ASSERT_TRUE(window().setTextInputArea(std::nullopt));
    expectTextInputArea({});

    constexpr fungl::Viewport caret{.position = {.x = 72, .y = 62}, .size = {.width = 1, .height = 22}};
    constexpr SDL_Rect moved{.x = 72, .y = 62, .w = 1, .h = 22};
    ASSERT_TRUE(window().setTextInputArea(caret));
    expectTextInputArea(moved);
    ASSERT_TRUE(window().setTextInput(false));
    expectTextInputArea({});
    window().close();
    EXPECT_TRUE(window().setTextInputArea(caret));
}

GPU_TEST_F(EventText, InvalidAreaDoesNotReplaceThePreviousPlacement)
{
    constexpr fungl::Size size{.width = 16, .height = 22};
    constexpr fungl::Viewport area{.size = size};
    ASSERT_TRUE(window().setTextInputArea(area, size.width));
    const auto reject = [&](fungl::Viewport invalid, int cursor = 0)
    {
        const auto result = window().setTextInputArea(invalid, cursor);
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, fungl::ErrorCode::InvalidOperation);
    };

    reject({.size = {.width = 0, .height = size.height}});
    reject({.size = {.width = size.width, .height = -1}});
    reject({.position = {.x = std::numeric_limits<float>::quiet_NaN()}, .size = size});
    reject({.position = {.y = std::numeric_limits<float>::max()}, .size = size});
    reject(area, -1);
    reject(area, size.width + 1);
    expectTextInputArea({.x = 0, .y = 0, .w = size.width, .h = size.height}, size.width);
}

GPU_TEST_F(EventText, DeliversCompositionKeysAndCommitsInArrivalOrder)
{
    std::vector<std::string> received;
    record(window(), received);
    ASSERT_TRUE(window().setTextInput(true));
    ASSERT_NO_FATAL_FAILURE(pushText(windowId(), "first"));
    ASSERT_NO_FATAL_FAILURE(pushEditing(windowId(), {.text = "e"}));
    ASSERT_NO_FATAL_FAILURE(pushKey(windowId()));
    ASSERT_NO_FATAL_FAILURE(pushEditing(windowId(), {.text = "\xC3\xA9"}));
    ASSERT_NO_FATAL_FAILURE(pushText(windowId(), "\xC3\xA9"));

    const auto result = window().processEvents();
    ASSERT_TRUE(result) << result.error().message;
    EXPECT_EQ(received, (std::vector<std::string>{"first", "edit:e", "key", "edit:\xC3\xA9", "\xC3\xA9"}));
}

GPU_TEST_F(EventText, SelectionUsesCodePointsAndCancellationDoesNotCommit)
{
    using Edit = fungl::EventTextEditing;
    std::vector<Edit> edits;
    int commits{};
    window().handleEvent([&](const Edit& event) { edits.push_back(event); }, [&](const fungl::EventText&) { ++commits; });
    ASSERT_TRUE(window().setTextInput(true));

    // Two code points in six bytes. The selection can change without changing the text.
    constexpr const char* text = "\xE3\x81\x8B\xE3\x81\xAA";
    constexpr std::array changes{
        Editing{.text = text, .start = 1, .length = 1},
        Editing{.text = text, .start = 2, .length = -1},
        Editing{.text = text, .start = -1, .length = 1},
        Editing{.text = ""},
    };

    for (const auto& change : changes)
    {
        pushEditing(windowId(), change);
    }

    ASSERT_TRUE(window().processEvents());
    EXPECT_EQ(commits, 0);
    const std::array expected{Edit{.text = text, .start = 1, .length = 1}, Edit{.text = text, .start = 2}, Edit{.text = text}, Edit{}};
    const auto fields = [](const Edit& edit) { return std::tie(edit.text, edit.start, edit.length); };
    EXPECT_TRUE(std::ranges::equal(edits, expected, {}, fields, fields));
}

GPU_TEST_F(EventText, OwnsCompositionAndRoutesTextToTheOwningWindow)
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

    std::string pending = "\xC3\xA9";
    ASSERT_NO_FATAL_FAILURE(pushEditing(otherId, {.text = pending.c_str()}));
    ASSERT_NO_FATAL_FAILURE(pushText(otherId, "elsewhere"));
    ASSERT_TRUE(window().processEvents());
    EXPECT_TRUE(std::empty(received));
    // The first poll routed the event. Its native storage can now be reused.
    std::ranges::fill(pending, 'x');
    EXPECT_TRUE(std::empty(otherReceived));
    ASSERT_TRUE(other->processEvents());
    EXPECT_EQ(otherReceived, (std::vector<std::string>{"edit:\xC3\xA9", "elsewhere"}));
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
    window().sendEvent(fungl::EventTextEditing{.text = "ignored"});
    window().sendEvent(fungl::EventText{.text = "ignored"});
    ASSERT_TRUE(window().processEvents());
    EXPECT_EQ(keys, 0);
    EXPECT_TRUE(window().isOpen());
}
