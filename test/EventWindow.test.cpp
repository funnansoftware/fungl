#include <SDL3/SDL.h>

#include "Test.h"

import std;
import fungl;

#include "support/InputWindow.h"

namespace
{
    using Type = fungl::EventWindow::Type;

    // Appending must not renumber the types an application may already rely on.
    static_assert(fungl::EventWindow{}.type == Type::Unknown);
    static_assert(std::to_underlying(Type::Unknown) == 0);
    static_assert(std::to_underlying(Type::Closed) == 1);
    static_assert(std::to_underlying(Type::Resized) == 2);
    static_assert(std::to_underlying(Type::Focused) == 3);
    static_assert(std::to_underlying(Type::LostFocus) == 4);
    constexpr int RedrawRequestedValue = 5;
    static_assert(std::to_underlying(Type::RedrawRequested) == RedrawRequestedValue);

    struct StateEvent
    {
        SDL_EventType sent;
        Type received;
    };

    constexpr std::array StateEvents{
        StateEvent{.sent = SDL_EVENT_WINDOW_MINIMIZED, .received = Type::Minimized},
        StateEvent{.sent = SDL_EVENT_WINDOW_MAXIMIZED, .received = Type::Maximized},
        StateEvent{.sent = SDL_EVENT_WINDOW_RESTORED, .received = Type::Restored},
        StateEvent{.sent = SDL_EVENT_WINDOW_SHOWN, .received = Type::Shown},
        StateEvent{.sent = SDL_EVENT_WINDOW_HIDDEN, .received = Type::Hidden},
        StateEvent{.sent = SDL_EVENT_WINDOW_ENTER_FULLSCREEN, .received = Type::EnteredFullscreen},
        StateEvent{.sent = SDL_EVENT_WINDOW_LEAVE_FULLSCREEN, .received = Type::LeftFullscreen},
        StateEvent{.sent = SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED, .received = Type::ScaleChanged},
        StateEvent{.sent = SDL_EVENT_WINDOW_MOVED, .received = Type::Moved},
        StateEvent{.sent = SDL_EVENT_WINDOW_DISPLAY_CHANGED, .received = Type::DisplayChanged},
        StateEvent{.sent = SDL_EVENT_WINDOW_SAFE_AREA_CHANGED, .received = Type::SafeAreaChanged},
    };

    class EventWindow : public test::InputWindow
    {
    protected:
        static constexpr SDL_KeyboardID Keyboard = 42;

        static auto pushState(SDL_WindowID id, SDL_EventType type) -> void
        {
            SDL_Event event{};
            event.window.type = type;
            event.window.windowID = id;
            ASSERT_TRUE(SDL_PushEvent(&event)) << SDL_GetError();
        }

        static auto pushEveryState(SDL_WindowID id) -> void
        {
            for (const auto& state : StateEvents)
            {
                ASSERT_NO_FATAL_FAILURE(pushState(id, state.sent));
            }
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

        static auto recordKeys(fungl::Window& window, int& keys) -> void
        {
            window.handleEvent(
                [&keys](const fungl::EventKeyboard& event)
                {
                    if (event.device == Keyboard)
                    {
                        ++keys;
                    }
                });
        }

        // The window system reports focus and redraws of its own, so keep only the state types.
        static auto record(fungl::Window& window, std::vector<Type>& received) -> void
        {
            window.handleEvent(
                [&received](fungl::EventWindow event)
                {
                    if (std::ranges::contains(StateEvents, event.type, &StateEvent::received))
                    {
                        received.push_back(event.type);
                    }
                });
        }
    };
}

GPU_TEST_F(EventWindow, ReportsEachWindowStateChangeInArrivalOrder)
{
    // Deliver what opening the window queued before recording.
    ASSERT_TRUE(window().processEvents());
    std::vector<Type> received;
    record(window(), received);

    ASSERT_NO_FATAL_FAILURE(pushEveryState(windowId()));
    const auto result = window().processEvents();
    ASSERT_TRUE(result) << result.error().message;
    EXPECT_TRUE(std::ranges::equal(received, StateEvents, {}, {}, &StateEvent::received));
}

GPU_TEST_F(EventWindow, RoutesStateChangesToTheOwningWindow)
{
    auto other = fungl::Window::create();
    ASSERT_TRUE(other) << other.error().message;
    int count{};
    const WindowList windows{SDL_GetWindows(&count), SDL_free};
    ASSERT_TRUE(windows) << SDL_GetError();
    ASSERT_EQ(count, 2);
    const std::span handles{windows.get(), 2};
    const auto first = SDL_GetWindowID(handles.front());
    const auto otherId = first == windowId() ? SDL_GetWindowID(handles.back()) : first;

    ASSERT_TRUE(window().processEvents());
    ASSERT_TRUE(other->processEvents());
    std::vector<Type> received;
    std::vector<Type> otherReceived;
    record(window(), received);
    record(*other, otherReceived);

    ASSERT_NO_FATAL_FAILURE(pushState(otherId, SDL_EVENT_WINDOW_MINIMIZED));
    ASSERT_TRUE(window().processEvents());
    EXPECT_TRUE(std::empty(received));
    ASSERT_TRUE(other->processEvents());
    EXPECT_EQ(otherReceived, (std::vector{Type::Minimized}));
}

GPU_TEST_F(EventWindow, KeepsItsPlaceAmongInput)
{
    ASSERT_TRUE(window().processEvents());
    std::vector<std::string> received;
    window().handleEvent(
        [&received](fungl::EventWindow event)
        {
            if (event.type == Type::Minimized)
            {
                received.emplace_back("minimized");
            }
            else if (event.type == Type::Restored)
            {
                received.emplace_back("restored");
            }
        },
        [&received](const fungl::EventKeyboard& event)
        {
            if (event.device == Keyboard)
            {
                received.emplace_back("key");
            }
        });

    ASSERT_NO_FATAL_FAILURE(pushState(windowId(), SDL_EVENT_WINDOW_MINIMIZED));
    ASSERT_NO_FATAL_FAILURE(pushKey(windowId()));
    ASSERT_NO_FATAL_FAILURE(pushState(windowId(), SDL_EVENT_WINDOW_RESTORED));
    ASSERT_TRUE(window().processEvents());
    EXPECT_EQ(received, (std::vector<std::string>{"minimized", "key", "restored"}));
}

GPU_TEST_F(EventWindow, IsIgnoredByHandlersWithoutAWindowCallback)
{
    int keys{};
    recordKeys(window(), keys);
    ASSERT_NO_FATAL_FAILURE(pushEveryState(windowId()));
    ASSERT_TRUE(window().processEvents());
    EXPECT_EQ(keys, 0);
    EXPECT_TRUE(window().isOpen());
}

GPU_TEST_F(EventWindow, ReportsHidingAndShowingTheWindow)
{
    auto* const handle = SDL_GetWindowFromID(windowId());
    ASSERT_NE(handle, nullptr);

    // Drain what opening the window queued, so only the changes below are recorded.
    SDL_SyncWindow(handle);
    ASSERT_TRUE(window().processEvents());
    std::vector<Type> received;
    record(window(), received);

    ASSERT_TRUE(SDL_HideWindow(handle)) << SDL_GetError();
    SDL_SyncWindow(handle);

    if ((SDL_GetWindowFlags(handle) & SDL_WINDOW_HIDDEN) == 0)
    {
        GTEST_SKIP() << "The window system did not hide the window";
    }

    ASSERT_TRUE(window().processEvents());
    EXPECT_TRUE(std::ranges::contains(received, Type::Hidden));

    received.clear();
    ASSERT_TRUE(SDL_ShowWindow(handle)) << SDL_GetError();
    SDL_SyncWindow(handle);

    if ((SDL_GetWindowFlags(handle) & SDL_WINDOW_HIDDEN) != 0)
    {
        GTEST_SKIP() << "The window system did not show the window";
    }

    ASSERT_TRUE(window().processEvents());
    EXPECT_TRUE(std::ranges::contains(received, Type::Shown));
}

GPU_TEST_F(EventWindow, DisplayInventoryChangesReachAllWindows)
{
    auto other = fungl::Window::create();
    ASSERT_TRUE(other);
    ASSERT_TRUE(window().processEvents());
    ASSERT_TRUE(other->processEvents());
    int first{};
    int second{};
    window().handleEvent([&](fungl::EventWindow event) { first += event.type == Type::DisplaysChanged; });
    other->handleEvent([&](fungl::EventWindow event) { second += event.type == Type::DisplaysChanged; });
    SDL_Event event{};
    event.type = SDL_EVENT_DISPLAY_REMOVED;
    ASSERT_TRUE(SDL_PushEvent(&event));
    ASSERT_TRUE(window().processEvents());
    EXPECT_EQ(first, 1);
    EXPECT_EQ(second, 0);
    ASSERT_TRUE(other->processEvents());
    EXPECT_EQ(second, 1);
}

GPU_TEST_F(EventWindow, LifecycleEventsClearHeldInputAndResumeOncePerWindowInQueueOrder)
{
    auto other = fungl::Window::create();
    ASSERT_TRUE(other);
    ASSERT_TRUE(window().processEvents());
    ASSERT_TRUE(other->processEvents());
    using Key = fungl::EventKeyboard::Key;
    constexpr std::array transitions{Type::Backgrounding, Type::Backgrounded, Type::Resuming, Type::Resumed};
    std::vector<Type> first;
    std::vector<Type> second;
    const auto record = [&](fungl::Window& owner, std::vector<Type>& received)
    {
        owner.handleEvent(
            [&](fungl::EventWindow change)
            {
                if (std::ranges::contains(transitions, change.type))
                {
                    EXPECT_FALSE(owner.input().held(Key::A));
                    EXPECT_FALSE(owner.input().pressed(Key::A));
                    received.push_back(change.type);
                }
            });
    };
    record(window(), first);
    record(*other, second);
    pushKey(windowId());
    ASSERT_TRUE(window().processEvents());
    ASSERT_TRUE(window().input().held(Key::A));

    for (const auto type :
         {SDL_EVENT_WILL_ENTER_BACKGROUND, SDL_EVENT_DID_ENTER_BACKGROUND, SDL_EVENT_WILL_ENTER_FOREGROUND, SDL_EVENT_DID_ENTER_FOREGROUND})
    {
        SDL_Event event{};
        event.type = type;
        ASSERT_TRUE(SDL_PushEvent(&event)) << SDL_GetError();
    }

    pushKey(windowId());
    EXPECT_TRUE(std::empty(first));
    ASSERT_TRUE(window().processEvents());
    EXPECT_TRUE(std::ranges::equal(first, transitions));
    EXPECT_TRUE(window().input().pressed(Key::A));
    EXPECT_TRUE(std::empty(second));
    ASSERT_TRUE(other->processEvents());
    EXPECT_TRUE(std::ranges::equal(second, transitions));
    window().clear();
    ASSERT_TRUE(window().display());
}
