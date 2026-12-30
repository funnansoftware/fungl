#include <SDL3/SDL.h>

#include "Test.h"

import std;
import fungl;

#include "support/InputWindow.h"

namespace
{
    using namespace std::chrono_literals;
    using Motors = std::pair<Uint16, Uint16>;

    constexpr fungl::GamepadRumble Pulse{.lowFrequency = 1, .highFrequency = 0.5F, .duration = 1s};
    constexpr Uint16 FullStrength = std::numeric_limits<Uint16>::max();
    constexpr Motors PulseMotors{FullStrength, 32768};

    class EventGamepad : public test::InputWindow
    {
    protected:
        using Event = fungl::EventGamepad;

        [[nodiscard]] auto device() const -> SDL_JoystickID
        {
            return device_;
        }

        [[nodiscard]] auto initializeHost() -> bool
        {
            hostInitialized_ = SDL_InitSubSystem(SDL_INIT_GAMEPAD);
            return hostInitialized_;
        }

        [[nodiscard]] static auto gamepadDescription() -> SDL_VirtualJoystickDesc
        {
            SDL_VirtualJoystickDesc description{};
            SDL_INIT_INTERFACE(&description);
            description.type = SDL_JOYSTICK_TYPE_GAMEPAD;
            description.naxes = SDL_GAMEPAD_AXIS_COUNT;
            description.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
            return description;
        }

        [[nodiscard]] auto attachGamepad(SDL_VirtualJoystickDesc description = gamepadDescription()) -> bool
        {
            description.userdata = this;
            device_ = SDL_AttachVirtualJoystick(&description);
            return device_ != 0;
        }

        [[nodiscard]] auto attachRumbleGamepad() -> bool
        {
            auto description = gamepadDescription();
            description.Rumble = rumble;
            return attachGamepad(description);
        }

        [[nodiscard]] auto motors() const -> Motors
        {
            return motors_;
        }

        auto failNextRumble() -> void
        {
            failRumble_ = true;
        }

        static auto SDLCALL rumble(void* userdata, Uint16 low, Uint16 high) noexcept -> bool
        {
            auto& pad = *static_cast<EventGamepad*>(userdata);

            if (std::exchange(pad.failRumble_, false))
            {
                return false;
            }

            pad.motors_ = {low, high};
            return true;
        }

        static auto expectNotConnected(const fungl::Window& target, std::uint32_t id) -> void
        {
            const auto info = target.gamepadInfo(id);
            ASSERT_FALSE(info);
            EXPECT_EQ(info.error().code, fungl::ErrorCode::GamepadNotConnected);

            const auto result = target.gamepadRumble(id, Pulse);
            ASSERT_FALSE(result);
            EXPECT_EQ(result.error().code, fungl::ErrorCode::GamepadNotConnected);
        }

        [[nodiscard]] auto collect(std::vector<Event>& events) const
        {
            return [this, &events](const Event& event)
            {
                if (event.device == device_)
                {
                    events.push_back(event);
                }
            };
        }

        [[nodiscard]] auto secondWindowId() const -> SDL_WindowID
        {
            int count{};
            const WindowList windows{SDL_GetWindows(&count), SDL_free};

            if (!windows || count != 2)
            {
                return 0;
            }

            const std::span openWindows{windows.get(), static_cast<std::size_t>(count)};
            const auto firstId = SDL_GetWindowID(openWindows.front());
            return firstId == windowId() ? SDL_GetWindowID(openWindows.back()) : firstId;
        }

        [[nodiscard]] static auto focus(SDL_WindowID id, SDL_EventType type = SDL_EVENT_WINDOW_FOCUS_GAINED) -> bool
        {
            SDL_Event event{};
            event.window.type = type;
            event.window.windowID = id;
            return SDL_PushEvent(&event);
        }

        [[nodiscard]] auto setControls(bool held) const -> bool
        {
            auto* joystick = SDL_GetJoystickFromID(device());

            // Pushed focus events change fungl's routing without changing the desktop's keyboard focus.
            if (joystick == nullptr || !SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1", SDL_HINT_OVERRIDE))
            {
                return false;
            }

            const Sint16 tilt = held ? SDL_JOYSTICK_AXIS_MIN / 2 : 0;
            const bool updated = SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, held)
                                 && SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_START, held)
                                 && SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTX, tilt)
                                 && SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHTX, tilt);
            SDL_UpdateJoysticks();
            return SDL_ResetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS) && updated;
        }

        [[nodiscard]] auto pushAxis(SDL_GamepadAxis axis, Sint16 value) const -> bool
        {
            SDL_Event event{};
            event.gaxis.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
            event.gaxis.which = device_;
            event.gaxis.axis = static_cast<Uint8>(axis);
            event.gaxis.value = value;
            return SDL_PushEvent(&event);
        }

        auto TearDown() -> void override
        {
            if (device_ != 0 && SDL_IsJoystickVirtual(device_))
            {
                EXPECT_TRUE(SDL_DetachVirtualJoystick(device_)) << SDL_GetError();
            }

            if (hostInitialized_)
            {
                SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
            }
        }

    private:
        SDL_JoystickID device_{};
        bool hostInitialized_{};
        Motors motors_;
        bool failRumble_{};
    };
}

GPU_TEST_F(EventGamepad, BroadcastsConnectionsAndRoutesButtonsByFocus)
{
    std::vector<Event> firstEvents;
    std::vector<Event> secondEvents;
    auto second = fungl::Window::create();
    ASSERT_TRUE(second) << second.error().message;
    const auto secondId = secondWindowId();
    ASSERT_NE(secondId, 0U) << SDL_GetError();

    window().handleEvent(collect(firstEvents));
    second->handleEvent(collect(secondEvents));
    ASSERT_TRUE(attachGamepad()) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());
    ASSERT_TRUE(second->processEvents());
    ASSERT_NE(SDL_GetGamepadFromID(device()), nullptr);
    ASSERT_EQ(std::size(firstEvents), 1U);
    ASSERT_EQ(std::size(secondEvents), 1U);
    EXPECT_EQ(firstEvents.front().type, Event::Type::Connected);
    EXPECT_EQ(secondEvents.front().type, Event::Type::Connected);

    // Queue both focus changes before polling so routing has to respect event order.
    ASSERT_TRUE(focus(windowId())) << SDL_GetError();
    SDL_Event button{};
    button.gbutton.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    button.gbutton.which = device();
    button.gbutton.button = SDL_GAMEPAD_BUTTON_SOUTH;
    button.gbutton.down = true;
    ASSERT_TRUE(SDL_PushEvent(&button)) << SDL_GetError();
    ASSERT_TRUE(focus(secondId)) << SDL_GetError();
    button.gbutton.type = SDL_EVENT_GAMEPAD_BUTTON_UP;
    button.gbutton.down = false;
    ASSERT_TRUE(SDL_PushEvent(&button)) << SDL_GetError();
    ASSERT_TRUE(second->processEvents());
    ASSERT_TRUE(window().processEvents());
    ASSERT_EQ(std::size(firstEvents), 2U);
    ASSERT_EQ(std::size(secondEvents), 2U);
    EXPECT_EQ(firstEvents.back().type, Event::Type::ButtonPressed);
    EXPECT_EQ(firstEvents.back().button, Event::Button::South);
    EXPECT_EQ(secondEvents.back().type, Event::Type::ButtonReleased);
    EXPECT_EQ(secondEvents.back().button, Event::Button::South);

    ASSERT_TRUE(SDL_DetachVirtualJoystick(device())) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());
    ASSERT_TRUE(second->processEvents());
    EXPECT_EQ(SDL_GetGamepadFromID(device()), nullptr);
    EXPECT_EQ(firstEvents.back().type, Event::Type::Disconnected);
    EXPECT_EQ(secondEvents.back().type, Event::Type::Disconnected);
}

GPU_TEST_F(EventGamepad, ReportsIdleControlsAndRefreshesTheMapping)
{
    auto description = gamepadDescription();
    description.name = "Courier Pad";
    description.Rumble = rumble;
    ASSERT_TRUE(attachGamepad(description)) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());

    const auto original = window().gamepadInfo(device());
    ASSERT_TRUE(original) << original.error().message;
    EXPECT_EQ(original->device, device());
    EXPECT_EQ(original->name, "Courier Pad");
    EXPECT_TRUE(original->hasButton(Event::Button::South));
    EXPECT_TRUE(original->hasAxis(Event::Axis::LeftX));
    EXPECT_TRUE(original->rumble);
    EXPECT_FALSE(original->triggerRumble);

    ASSERT_TRUE(SDL_SetGamepadMapping(device(), "*,Flight Stick,start:b0,righty:a0,")) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());
    const auto current = window().gamepadInfo(device());
    ASSERT_TRUE(current) << current.error().message;
    EXPECT_EQ(current->name, "Flight Stick");
    EXPECT_EQ(current->buttons, (std::vector{Event::Button::Start}));
    EXPECT_EQ(current->axes, (std::vector{Event::Axis::RightY}));
    EXPECT_TRUE(current->hasButton(Event::Button::Start));
    EXPECT_TRUE(current->hasAxis(Event::Axis::RightY));
    EXPECT_FALSE(current->hasButton(Event::Button::South));
    EXPECT_FALSE(current->hasAxis(Event::Axis::LeftX));
    EXPECT_EQ(original->name, "Courier Pad");
    EXPECT_TRUE(original->hasButton(Event::Button::South));
}

GPU_TEST_F(EventGamepad, WindowsCanReplaceAndStopTheSameRumble)
{
    ASSERT_TRUE(attachRumbleGamepad()) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());
    auto second = fungl::Window::create();
    ASSERT_TRUE(second) << second.error().message;

    ASSERT_TRUE(window().gamepadRumble(device(), Pulse));
    EXPECT_EQ(motors(), PulseMotors);
    ASSERT_TRUE(second->gamepadRumble(device(), {.highFrequency = 1, .duration = 65535ms}));
    EXPECT_EQ(motors(), (Motors{0, FullStrength}));
    ASSERT_TRUE(window().gamepadRumble(device(), {}));
    EXPECT_EQ(motors(), Motors{});

    for (const auto stop : {fungl::GamepadRumble{.duration = 1s}, fungl::GamepadRumble{.lowFrequency = 1, .duration = 0ms}})
    {
        ASSERT_TRUE(second->gamepadRumble(device(), Pulse));
        EXPECT_EQ(motors(), PulseMotors);
        ASSERT_TRUE(window().gamepadRumble(device(), stop));
        EXPECT_EQ(motors(), Motors{});
    }
}

GPU_TEST_F(EventGamepad, InvalidRumblePreservesTheActiveEffect)
{
    using fungl::GamepadRumble;
    constexpr std::array invalid{
        GamepadRumble{.lowFrequency = -1, .duration = 1s},
        GamepadRumble{.highFrequency = 2, .duration = 1s},
        GamepadRumble{.lowFrequency = std::numeric_limits<float>::quiet_NaN(), .duration = 1s},
        GamepadRumble{.highFrequency = std::numeric_limits<float>::infinity(), .duration = 1s},
        GamepadRumble{.lowFrequency = 1, .duration = -1ms},
        GamepadRumble{.lowFrequency = 1, .duration = 65536ms},
    };
    ASSERT_TRUE(attachRumbleGamepad()) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());
    ASSERT_TRUE(window().gamepadRumble(device(), Pulse));

    for (const auto& effect : invalid)
    {
        const auto result = window().gamepadRumble(device(), effect);
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, fungl::ErrorCode::InvalidOperation);
        EXPECT_EQ(motors(), PulseMotors);
    }
}

GPU_TEST_F(EventGamepad, CanRetryFailedRumbleAndUnplugDuringPlayback)
{
    ASSERT_TRUE(attachRumbleGamepad()) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());
    failNextRumble();
    const auto result = window().gamepadRumble(device(), Pulse);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, fungl::ErrorCode::GamepadRumbleFailed);
    EXPECT_EQ(motors(), Motors{});
    ASSERT_TRUE(window().gamepadRumble(device(), Pulse));
    EXPECT_EQ(motors(), PulseMotors);

    ASSERT_TRUE(SDL_DetachVirtualJoystick(device())) << SDL_GetError();
    expectNotConnected(window(), device());
    ASSERT_TRUE(window().processEvents());
    expectNotConnected(window(), device());
}

GPU_TEST_F(EventGamepad, RejectsDisconnectedIdsBeforeEveryWindowHasPolled)
{
    expectNotConnected(window(), 0);
    auto description = gamepadDescription();
    description.name = "Trigger Pad";
    description.RumbleTriggers = rumble;
    ASSERT_TRUE(attachGamepad(description)) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());
    auto second = fungl::Window::create();
    ASSERT_TRUE(second) << second.error().message;
    ASSERT_TRUE(second->processEvents());
    const auto info = second->gamepadInfo(device());
    ASSERT_TRUE(info) << info.error().message;
    EXPECT_FALSE(info->rumble);
    EXPECT_TRUE(info->triggerRumble);
    const auto result = second->gamepadRumble(device(), Pulse);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, fungl::ErrorCode::GamepadRumbleUnsupported);
    EXPECT_EQ(motors(), Motors{});

    ASSERT_TRUE(SDL_DetachVirtualJoystick(device())) << SDL_GetError();
    expectNotConnected(window(), device());
    ASSERT_TRUE(window().processEvents());
    ASSERT_TRUE(std::ranges::contains(second->input().gamepads(), device()));
    expectNotConnected(*second, device());
    ASSERT_TRUE(second->processEvents());
    EXPECT_FALSE(std::ranges::contains(second->input().gamepads(), device()));

    // Late input must not recreate a disconnected device.
    ASSERT_TRUE(focus(windowId())) << SDL_GetError();
    ASSERT_TRUE(pushAxis(SDL_GAMEPAD_AXIS_LEFTX, SDL_JOYSTICK_AXIS_MAX)) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());
    EXPECT_FALSE(std::ranges::contains(window().input().gamepads(), device()));
    expectNotConnected(window(), device());
    EXPECT_EQ(info->name, "Trigger Pad");
    EXPECT_TRUE(info->hasAxis(Event::Axis::LeftX));
}

GPU_TEST_F(EventGamepad, FindsConnectedGamepadsAfterTheHostConsumedTheirEvents)
{
    ASSERT_TRUE(initializeHost()) << SDL_GetError();
    ASSERT_TRUE(attachGamepad()) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());
    auto moved = std::move(window());
    expectNotConnected(window(), device());
    ASSERT_TRUE(moved.gamepadInfo(device()));
    moved.close();
    expectNotConnected(moved, device());
    ASSERT_TRUE(SDL_WasInit(SDL_INIT_GAMEPAD));
    ASSERT_EQ(SDL_GetGamepadFromID(device()), nullptr);

    std::vector<Event> events;
    auto reopened = fungl::Window::create();
    ASSERT_TRUE(reopened) << reopened.error().message;
    reopened->handleEvent(collect(events));
    ASSERT_TRUE(reopened->processEvents());
    ASSERT_NE(SDL_GetGamepadFromID(device()), nullptr);
    ASSERT_EQ(std::size(events), 1U);
    EXPECT_EQ(events.front().type, Event::Type::Connected);
}

GPU_TEST_F(EventGamepad, SkipsAGamepadThatIsGoneBeforeItsEventIsRead)
{
    std::vector<Event> events;
    window().handleEvent(collect(events));
    ASSERT_TRUE(attachGamepad()) << SDL_GetError();
    ASSERT_TRUE(SDL_DetachVirtualJoystick(device())) << SDL_GetError();
    const auto polled = window().processEvents();
    ASSERT_TRUE(polled) << polled.error().message;
    EXPECT_TRUE(std::empty(events));
    expectNotConnected(window(), device());

    ASSERT_TRUE(attachGamepad()) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());
    ASSERT_EQ(std::size(events), 1U);
    EXPECT_EQ(events.front().type, Event::Type::Connected);
}

GPU_TEST_F(EventGamepad, NewWindowReceivesExistingConnections)
{
    ASSERT_TRUE(attachGamepad()) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());
    std::vector<Event> events;
    auto second = fungl::Window::create();
    ASSERT_TRUE(second) << second.error().message;
    second->handleEvent(collect(events));
    ASSERT_TRUE(second->processEvents());
    ASSERT_EQ(std::size(events), 1U);
    EXPECT_EQ(events.front().type, Event::Type::Connected);
    EXPECT_TRUE(std::ranges::contains(second->input().gamepads(), device()));
}

GPU_TEST_F(EventGamepad, IgnoresInputWhileNoWindowHasFocus)
{
    std::vector<Event> events;
    window().handleEvent(collect(events));
    ASSERT_TRUE(attachGamepad()) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());
    events.clear();

    ASSERT_TRUE(focus(windowId())) << SDL_GetError();
    ASSERT_TRUE(focus(windowId(), SDL_EVENT_WINDOW_FOCUS_LOST)) << SDL_GetError();
    ASSERT_TRUE(pushAxis(SDL_GAMEPAD_AXIS_LEFTX, SDL_JOYSTICK_AXIS_MIN));
    ASSERT_TRUE(focus(windowId())) << SDL_GetError();
    ASSERT_TRUE(pushAxis(SDL_GAMEPAD_AXIS_LEFTX, SDL_JOYSTICK_AXIS_MAX));
    ASSERT_TRUE(window().processEvents());
    ASSERT_EQ(std::size(events), 1U);
    EXPECT_EQ(events.front().type, Event::Type::AxisMoved);
    EXPECT_FLOAT_EQ(events.front().value, 1.0F);
}

GPU_TEST_F(EventGamepad, RestoresHeldControlsAndFilteredAxesOnlyWhenRequested)
{
    constexpr fungl::GamepadDeadZones zones{.leftStick = 0.25F, .rightStick = 0.75F};
    constexpr float filtered = -1.0F / 3;
    std::vector<Event> events;
    auto second = fungl::Window::create({.restoreHeldInput = true});
    ASSERT_TRUE(second) << second.error().message;
    const auto secondId = secondWindowId();
    ASSERT_NE(secondId, 0U) << SDL_GetError();
    ASSERT_TRUE(attachGamepad()) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());
    ASSERT_TRUE(second->processEvents());
    ASSERT_TRUE(second->setGamepadDeadZones(device(), zones));
    const auto& input = second->input();
    ASSERT_TRUE(focus(secondId)) << SDL_GetError();
    ASSERT_TRUE(setControls(true)) << SDL_GetError();
    ASSERT_TRUE(second->processEvents());
    ASSERT_TRUE(input.held(device(), Event::Button::DPadRight));

    ASSERT_TRUE(focus(secondId, SDL_EVENT_WINDOW_FOCUS_LOST)) << SDL_GetError();
    ASSERT_TRUE(second->processEvents());
    EXPECT_TRUE(std::empty(input.gamepadButtonsHeld(device())));
    EXPECT_TRUE(std::empty(input.gamepadAxesActive(device())));
    second->handleEvent(collect(events));
    ASSERT_TRUE(setControls(false)) << SDL_GetError();
    ASSERT_TRUE(setControls(true)) << SDL_GetError();
    ASSERT_TRUE(second->processEvents());
    EXPECT_TRUE(std::empty(input.gamepadButtonsHeld(device())));
    EXPECT_TRUE(std::empty(input.gamepadAxesActive(device())));

    ASSERT_TRUE(focus(windowId())) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());
    EXPECT_TRUE(std::empty(window().input().gamepadButtonsHeld(device())));
    EXPECT_TRUE(std::empty(window().input().gamepadAxesActive(device())));

    ASSERT_TRUE(focus(secondId)) << SDL_GetError();
    ASSERT_TRUE(second->processEvents());
    EXPECT_TRUE(std::empty(events));
    EXPECT_TRUE(input.held(device(), Event::Button::DPadRight));
    EXPECT_TRUE(input.held(device(), Event::Button::Start));
    EXPECT_TRUE(std::empty(input.gamepadButtonsPressed(device())));
    EXPECT_TRUE(std::empty(input.gamepadButtonsReleased(device())));
    EXPECT_FLOAT_EQ(input.axis(device(), Event::Axis::LeftX), filtered);
    EXPECT_FLOAT_EQ(input.axis(device(), Event::Axis::RightX), 0.0F);
    EXPECT_TRUE(std::empty(input.gamepadAxesChanged(device())));

    ASSERT_TRUE(setControls(false)) << SDL_GetError();
    ASSERT_TRUE(second->processEvents());
    EXPECT_TRUE(input.released(device(), Event::Button::Start));
    EXPECT_FALSE(input.held(device(), Event::Button::DPadRight));
    EXPECT_FLOAT_EQ(input.axis(device(), Event::Axis::LeftX), 0.0F);

    // Re-reading live hardware at remap or focus would consume this later press.
    ASSERT_TRUE(focus(secondId, SDL_EVENT_WINDOW_FOCUS_LOST)) << SDL_GetError();
    SDL_Event remap{};
    remap.gdevice.type = SDL_EVENT_GAMEPAD_REMAPPED;
    remap.gdevice.which = device();
    ASSERT_TRUE(SDL_PushEvent(&remap)) << SDL_GetError();
    ASSERT_TRUE(focus(secondId)) << SDL_GetError();
    ASSERT_TRUE(setControls(true)) << SDL_GetError();
    ASSERT_TRUE(second->processEvents());
    EXPECT_TRUE(input.pressed(device(), Event::Button::Start));
    EXPECT_TRUE(input.pressed(device(), Event::Button::DPadRight));
}

GPU_TEST_F(EventGamepad, RestoresTheControlsAtFocusBeforeDispatchingALaterRelease)
{
    constexpr float tilt = -0.5F;
    bool heldOnFocus{};
    auto second = fungl::Window::create({.restoreHeldInput = true});
    ASSERT_TRUE(second) << second.error().message;
    const auto secondId = secondWindowId();
    ASSERT_NE(secondId, 0U) << SDL_GetError();
    ASSERT_TRUE(attachGamepad()) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());
    ASSERT_TRUE(second->processEvents());
    ASSERT_TRUE(focus(secondId, SDL_EVENT_WINDOW_FOCUS_LOST)) << SDL_GetError();
    ASSERT_TRUE(focus(windowId())) << SDL_GetError();
    ASSERT_TRUE(setControls(true)) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());

    const auto& input = second->input();
    // A local notification must not sample hardware or change the shared focus.
    second->sendEvent(fungl::EventWindow{fungl::EventWindow::Type::Focused});
    ASSERT_TRUE(second->processEvents());
    EXPECT_FALSE(input.held(device(), Event::Button::Start));
    EXPECT_FLOAT_EQ(input.axis(device(), Event::Axis::LeftX), 0.0F);

    second->handleEvent(
        [&](const fungl::EventWindow& event)
        {
            if (event.type == fungl::EventWindow::Type::Focused)
            {
                heldOnFocus = input.held(device(), Event::Button::Start);
                EXPECT_FLOAT_EQ(input.axis(device(), Event::Axis::LeftX), tilt);
                EXPECT_TRUE(std::empty(input.gamepadButtonsPressed(device())));
                EXPECT_TRUE(std::empty(input.gamepadAxesChanged(device())));
            }
        });

    // The first window routes the focus event. The second polls only after the physical release.
    ASSERT_TRUE(focus(secondId)) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());
    EXPECT_FALSE(input.held(device(), Event::Button::Start));
    ASSERT_TRUE(setControls(false)) << SDL_GetError();
    ASSERT_TRUE(second->processEvents());
    EXPECT_TRUE(heldOnFocus);
    EXPECT_TRUE(input.released(device(), Event::Button::Start));
    EXPECT_FALSE(input.held(device(), Event::Button::Start));
    EXPECT_FLOAT_EQ(input.axis(device(), Event::Axis::LeftX), 0.0F);
}

GPU_TEST_F(EventGamepad, NormalizesSignedSticksAndUnipolarTriggers)
{
    std::vector<Event> events;
    window().handleEvent(collect(events));
    ASSERT_TRUE(attachGamepad()) << SDL_GetError();
    ASSERT_TRUE(window().processEvents());
    events.clear();

    ASSERT_TRUE(focus(windowId())) << SDL_GetError();
    ASSERT_TRUE(pushAxis(SDL_GAMEPAD_AXIS_LEFTX, SDL_JOYSTICK_AXIS_MIN));
    ASSERT_TRUE(pushAxis(SDL_GAMEPAD_AXIS_LEFTY, SDL_JOYSTICK_AXIS_MIN / 2));
    ASSERT_TRUE(pushAxis(SDL_GAMEPAD_AXIS_RIGHTX, 0));
    ASSERT_TRUE(pushAxis(SDL_GAMEPAD_AXIS_RIGHTY, SDL_JOYSTICK_AXIS_MAX));
    ASSERT_TRUE(pushAxis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, -1));
    ASSERT_TRUE(pushAxis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MAX));
    ASSERT_TRUE(window().processEvents());

    using enum Event::Axis;
    constexpr std::array axes{LeftX, LeftY, RightX, RightY, LeftTrigger, RightTrigger};
    constexpr std::array values{-1.0F, -0.5F, 0.0F, 1.0F, 0.0F, 1.0F};
    static_assert(std::size(axes) == std::size(values));
    ASSERT_EQ(std::size(events), std::size(axes));

    for (auto&& [event, axis, value] : std::views::zip(events, axes, values))
    {
        EXPECT_EQ(event.type, Event::Type::AxisMoved);
        EXPECT_EQ(event.axis, axis);
        EXPECT_FLOAT_EQ(event.value, value);
        EXPECT_FLOAT_EQ(window().input().axis(device(), axis), value);
    }
}
