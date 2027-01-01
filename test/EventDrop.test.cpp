#include <SDL3/SDL.h>

#include "Test.h"

import std;
import fungl;

#include "support/InputWindow.h"

namespace
{
    using Drop = fungl::EventDrop;
    using Type = Drop::Type;
    constexpr fungl::Point Location{.x = 12.5F, .y = 20.25F};

    class EventDrop : public test::InputWindow
    {
    protected:
        static auto push(SDL_WindowID id, SDL_EventType type, const char* data = nullptr) -> void
        {
            SDL_Event event{};
            event.drop.type = type;
            event.drop.windowID = id;
            event.drop.data = data;
            event.drop.x = Location.x;
            event.drop.y = Location.y;
            ASSERT_TRUE(SDL_PushEvent(&event)) << SDL_GetError();
        }
    };
}

GPU_TEST_F(EventDrop, OwnsOrderedFilesAndTextUntilTheTargetPolls)
{
    auto other = fungl::Window::create();
    ASSERT_TRUE(other) << other.error().message;
    std::vector<Drop> received;
    std::vector<Type> elsewhere;
    window().handleEvent([&](Drop drop) { received.push_back(std::move(drop)); });
    other->handleEvent([&](const Drop& drop) { elsewhere.push_back(drop.type); });

    constexpr std::u8string_view name = u8"folder/\u65E5\u672C\u8A9E.png";
    std::string file{std::begin(name), std::end(name)};
    std::string text = "caf\xC3\xA9";
    push(windowId(), SDL_EVENT_DROP_BEGIN);
    push(windowId(), SDL_EVENT_DROP_POSITION);
    push(windowId(), SDL_EVENT_DROP_FILE, file.c_str());
    push(windowId(), SDL_EVENT_DROP_TEXT, text.c_str());
    push(windowId(), SDL_EVENT_DROP_FILE, "second.png");
    push(windowId(), SDL_EVENT_DROP_COMPLETE);
    ASSERT_TRUE(other->processEvents());
    EXPECT_TRUE(std::empty(elsewhere));
    EXPECT_TRUE(std::empty(received));
    file.front() = '!';
    text.front() = '!';
    ASSERT_TRUE(window().processEvents());

    constexpr std::array expected{Type::Began, Type::Moved, Type::File, Type::Text, Type::File, Type::Completed};
    ASSERT_TRUE(std::ranges::equal(received, expected, {}, &Drop::type));
    EXPECT_EQ(received[1].position, Location);
    EXPECT_EQ(received[2].path, std::filesystem::path{name});
    EXPECT_EQ(received[3].text, "caf\xC3\xA9");
    EXPECT_EQ(received[4].path, "second.png");
}

GPU_TEST_F(EventDrop, EndingWithoutAPayloadCancelsOnlyThatDrag)
{
    std::vector<Type> received;
    window().handleEvent([&](const Drop& event) { received.push_back(event.type); });
    push(windowId(), SDL_EVENT_DROP_BEGIN);
    push(windowId(), SDL_EVENT_DROP_TEXT);
    push(windowId(), SDL_EVENT_DROP_FILE, "");
    push(windowId(), SDL_EVENT_DROP_COMPLETE);
    push(windowId(), SDL_EVENT_DROP_BEGIN);
    push(windowId(), SDL_EVENT_DROP_TEXT, "ok");
    ASSERT_TRUE(window().processEvents());
    push(windowId(), SDL_EVENT_DROP_COMPLETE);
    ASSERT_TRUE(window().processEvents());
    EXPECT_EQ(received, (std::vector{Type::Began, Type::Cancelled, Type::Began, Type::Text, Type::Completed}));
}

GPU_TEST_F(EventDrop, ClosingATargetDiscardsBothQueuedAndLateDrops)
{
    auto other = fungl::Window::create();
    ASSERT_TRUE(other);
    int count{};
    const auto record = [&](const Drop&) { ++count; };
    window().handleEvent(record);
    other->handleEvent(record);
    const auto id = windowId();
    push(id, SDL_EVENT_DROP_FILE, "queued.png");
    ASSERT_TRUE(other->processEvents());
    window().close();
    push(id, SDL_EVENT_DROP_FILE, "late.png");
    ASSERT_TRUE(other->processEvents());
    ASSERT_TRUE(window().processEvents());
    EXPECT_EQ(count, 0);
}
