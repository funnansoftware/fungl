#include "Test.h"

import std;
import fungl;

namespace
{
    using fungl::EventGamepad;
    using fungl::EventKeyboard;
    using fungl::EventMouse;
    using fungl::EventTouch;
    using fungl::GamepadAxisState;
    using fungl::GamepadDeadZones;
    using Key = EventKeyboard::Key;
    using MouseButton = EventMouse::Button;
    using Button = EventGamepad::Button;
    using Axis = EventGamepad::Axis;

    constexpr std::uint32_t First = 17;
    constexpr std::uint32_t Second = 42;
}

UNIT_TEST(InputState, KeyTransitionsLastOneFrameAndIgnoreRepeatsAndDuplicates)
{
    fungl::InputState input;
    const EventKeyboard press{.key = Key::W};
    const EventKeyboard release{.type = EventKeyboard::Type::Released, .key = Key::W};
    EXPECT_FALSE(input.held(Key::W));
    input.handleEvent(press);
    EXPECT_TRUE(input.pressed(Key::W));
    EXPECT_TRUE(input.held(Key::W));
    EXPECT_TRUE(input.pressed(Key::W));
    EXPECT_FALSE(input.released(Key::W));

    input.beginFrame();
    input.handleEvent(EventKeyboard{.key = Key::W, .repeat = true});
    input.handleEvent(press);
    EXPECT_TRUE(input.held(Key::W));
    EXPECT_FALSE(input.pressed(Key::W));

    input.handleEvent(EventKeyboard{.type = EventKeyboard::Type::Released, .key = Key::W, .repeat = true});
    EXPECT_FALSE(input.held(Key::W));
    EXPECT_TRUE(input.released(Key::W));
    input.beginFrame();
    input.handleEvent(release);
    EXPECT_FALSE(input.released(Key::W));
}

UNIT_TEST(InputState, KeyListsKeepFirstTransitionsAndOrderHeldKeysByTheirLatestPress)
{
    using enum EventKeyboard::Type;
    fungl::InputState input;
    input.handleEvent(EventKeyboard{.key = Key::D});
    input.handleEvent(EventKeyboard{.key = Key::W});
    input.handleEvent(EventKeyboard{.key = Key::A});
    input.handleEvent(EventKeyboard{.type = Released, .key = Key::D});
    input.handleEvent(EventKeyboard{.type = Released, .key = Key::A});
    input.handleEvent(EventKeyboard{.key = Key::D});
    input.handleEvent(EventKeyboard{.key = Key::A});
    input.handleEvent(EventKeyboard{.type = Released, .key = Key::A});
    input.handleEvent(EventKeyboard{.key = Key::W, .repeat = true});
    input.handleEvent(EventKeyboard{.key = Key::W});
    EXPECT_TRUE(std::ranges::equal(input.keysHeld(), std::array{Key::W, Key::D}));
    EXPECT_TRUE(std::ranges::equal(input.keysPressed(), std::array{Key::D, Key::W, Key::A}));
    EXPECT_TRUE(std::ranges::equal(input.keysReleased(), std::array{Key::D, Key::A}));

    input.beginFrame();
    EXPECT_TRUE(std::ranges::equal(input.keysHeld(), std::array{Key::W, Key::D}));
    EXPECT_TRUE(std::empty(input.keysPressed()));
    EXPECT_TRUE(std::empty(input.keysReleased()));
}

UNIT_TEST(InputState, KeyListsCanHoldEveryKnownKeyAtOnce)
{
    const auto keys =
        std::views::iota(1, static_cast<int>(Key::MediaPreviousTrack) + 1) | std::views::transform([](int index) { return static_cast<Key>(index); });
    fungl::InputState input;

    for (const auto key : keys)
    {
        input.handleEvent(EventKeyboard{.key = key});
    }

    EXPECT_TRUE(std::ranges::equal(input.keysHeld(), keys));
    EXPECT_TRUE(std::ranges::equal(input.keysPressed(), keys));
    input.beginFrame();

    for (const auto key : keys)
    {
        input.handleEvent(EventKeyboard{.type = EventKeyboard::Type::Released, .key = key});
    }

    EXPECT_TRUE(std::empty(input.keysHeld()));
    EXPECT_TRUE(std::ranges::equal(input.keysReleased(), keys));
}

UNIT_TEST(InputState, MouseTapReportsBothTransitionsWhileAnotherButtonStaysHeld)
{
    using enum EventMouse::Type;
    fungl::InputState input;
    input.handleEvent(EventMouse{.type = ButtonPressed, .button = MouseButton::X2});
    input.handleEvent(EventMouse{.type = ButtonPressed, .button = MouseButton::Left});
    input.handleEvent(EventMouse{.type = ButtonReleased, .button = MouseButton::Left});
    EXPECT_TRUE(input.pressed(MouseButton::Left));
    EXPECT_TRUE(input.released(MouseButton::Left));
    EXPECT_FALSE(input.held(MouseButton::Left));
    EXPECT_TRUE(std::ranges::equal(input.mouseButtonsHeld(), std::array{MouseButton::X2}));
    EXPECT_TRUE(std::ranges::equal(input.mouseButtonsPressed(), std::array{MouseButton::X2, MouseButton::Left}));
    EXPECT_TRUE(std::ranges::equal(input.mouseButtonsReleased(), std::array{MouseButton::Left}));

    input.beginFrame();
    EXPECT_TRUE(std::empty(input.mouseButtonsPressed()));
    EXPECT_TRUE(std::empty(input.mouseButtonsReleased()));
    EXPECT_FALSE(input.pressed(MouseButton::Left));
    EXPECT_FALSE(input.released(MouseButton::Left));
    EXPECT_TRUE(input.held(MouseButton::X2));
    EXPECT_FALSE(input.pressed(MouseButton::X2));
}

UNIT_TEST(InputState, MousePositionFollowsTheLastEventWithCoordinates)
{
    using enum EventMouse::Type;
    constexpr fungl::Point start{.x = 10.5F, .y = 20};
    constexpr fungl::Point end{.x = 12, .y = 17.25F};
    fungl::InputState input;
    EXPECT_EQ(input.mousePosition(), fungl::Point{});
    EXPECT_EQ(input.mouseDelta(), fungl::Point{});
    EXPECT_EQ(input.wheelDelta(), fungl::Point{});

    input.handleEvent(EventMouse{.type = Moved, .position = start});
    EXPECT_EQ(input.mousePosition(), start);
    input.handleEvent(EventMouse{.type = ButtonPressed, .position = end, .button = MouseButton::Left});
    EXPECT_EQ(input.mousePosition(), end);
    input.handleEvent(EventMouse{.type = ButtonReleased, .position = start, .button = MouseButton::Left});
    EXPECT_EQ(input.mousePosition(), start);
    input.handleEvent(EventMouse{.type = WheelScrolled, .position = end});
    EXPECT_EQ(input.mousePosition(), end);
    input.handleEvent(EventMouse{.type = Left});
    EXPECT_EQ(input.mousePosition(), end);
    input.handleEvent(EventMouse{.type = Entered});
    EXPECT_EQ(input.mousePosition(), end);
    EXPECT_EQ(input.mouseDelta(), fungl::Point{});
}

UNIT_TEST(InputState, AccumulatesMouseAndWheelDeltasSeparatelyAcrossDevices)
{
    using enum EventMouse::Type;
    constexpr fungl::Point position{.x = 120, .y = 80};
    constexpr fungl::Point motion{.x = 1.5F, .y = -2};
    constexpr fungl::Point scroll{.x = -0.25F, .y = 0.5F};
    constexpr fungl::Point totalMotion{.x = 3, .y = -4};
    constexpr fungl::Point totalScroll{.x = -0.5F, .y = 1};
    fungl::InputState input;
    input.handleEvent(EventMouse{.type = Moved, .device = First, .position = position, .delta = motion});
    input.handleEvent(EventMouse{.type = WheelScrolled, .device = First, .position = position, .delta = scroll});
    input.handleEvent(EventMouse{.type = Moved, .device = Second, .position = position, .delta = motion, .synthetic = true});
    input.handleEvent(EventMouse{.type = WheelScrolled, .device = Second, .position = position, .delta = scroll, .synthetic = true});
    EXPECT_EQ(input.mouseDelta(), totalMotion);
    EXPECT_EQ(input.wheelDelta(), totalScroll);

    input.beginFrame();
    EXPECT_EQ(input.mousePosition(), position);
    EXPECT_EQ(input.mouseDelta(), fungl::Point{});
    EXPECT_EQ(input.wheelDelta(), fungl::Point{});
}

UNIT_TEST(InputState, FocusLossClearsDeltasAndKeepsTheLastMousePosition)
{
    using enum EventMouse::Type;
    constexpr fungl::Point position{.x = 80, .y = 60};
    fungl::InputState input;
    input.handleEvent(EventMouse{.type = Moved, .position = position, .delta = {.x = 1}});
    input.handleEvent(EventMouse{.type = WheelScrolled, .position = position, .delta = {.y = -1}});
    input.handleEvent(fungl::EventWindow{.type = fungl::EventWindow::Type::LostFocus});
    EXPECT_EQ(input.mousePosition(), position);
    EXPECT_EQ(input.mouseDelta(), fungl::Point{});
    EXPECT_EQ(input.wheelDelta(), fungl::Point{});
}

UNIT_TEST(InputState, DistinguishesAllBitsOfTheTouchDeviceAndFingerIds)
{
    using enum EventTouch::Type;
    constexpr std::uint64_t device = 0x8000'0000'0000'0001ULL;
    constexpr std::uint64_t finger = 0x8000'0000'0000'0002ULL;
    fungl::InputState input;
    input.handleEvent(EventTouch{.device = device, .finger = finger, .synthetic = true});
    input.handleEvent(EventTouch{.device = 1, .finger = finger});
    input.handleEvent(EventTouch{.device = device, .finger = 2});
    EXPECT_EQ(std::size(input.touches()), 3U);
    EXPECT_TRUE(input.touch(device, finger));
    EXPECT_FALSE(input.touch(1, 2));
    EXPECT_TRUE(input.pressed(device, finger));
    EXPECT_FALSE(input.pressed(1, 2));

    input.handleEvent(EventTouch{.type = Released, .device = 1, .finger = finger});
    input.handleEvent(EventTouch{.type = Canceled, .device = device, .finger = 2});
    EXPECT_FALSE(input.touch(1, finger));
    EXPECT_FALSE(input.touch(device, 2));
    ASSERT_EQ(std::size(input.touches()), 1U);
    const auto& remaining = input.touches().front();
    EXPECT_EQ(remaining.device, device);
    EXPECT_EQ(remaining.finger, finger);
    EXPECT_TRUE(remaining.synthetic);
}

UNIT_TEST(InputState, SameFrameTouchRetainsPressAndReleaseSnapshots)
{
    using enum EventTouch::Type;
    constexpr fungl::Point start{.x = 10, .y = 15};
    constexpr fungl::Point end{.x = 16, .y = 20};
    constexpr fungl::Point motion{.x = 1, .y = -2};
    constexpr fungl::Point total{.x = 2, .y = -4};
    constexpr float pressure = 0.75F;
    fungl::InputState input;
    input.handleEvent(EventTouch{.position = start, .delta = motion, .pressure = pressure});
    input.handleEvent(EventTouch{.type = Moved, .delta = motion, .pressure = 1});
    input.handleEvent(EventTouch{.type = Moved, .delta = motion, .pressure = 1});
    input.handleEvent(EventTouch{.type = Released, .position = end, .delta = motion});
    EXPECT_FALSE(input.touch(0, 0));
    EXPECT_TRUE(input.pressed(0, 0));
    EXPECT_TRUE(input.released(0, 0));
    EXPECT_FALSE(input.canceled(0, 0));

    ASSERT_EQ(std::size(input.touchesPressed()), 1U);
    const auto& press = input.touchesPressed().front();
    EXPECT_EQ(press.position, start);
    EXPECT_EQ(press.delta, fungl::Point{});
    EXPECT_FLOAT_EQ(press.pressure, pressure);
    ASSERT_EQ(std::size(input.touchesReleased()), 1U);
    const auto& release = input.touchesReleased().front();
    EXPECT_EQ(release.position, end);
    EXPECT_EQ(release.delta, total);
    EXPECT_FLOAT_EQ(release.pressure, 0);
}

UNIT_TEST(InputState, RepeatedTapsWithTheSameIdsRemainInEventOrder)
{
    using enum EventTouch::Type;
    constexpr fungl::Point first{.x = 10, .y = 20};
    constexpr fungl::Point second{.x = 30, .y = 40};
    fungl::InputState input;

    for (const auto position : {first, second})
    {
        input.handleEvent(EventTouch{.position = position});
        input.handleEvent(EventTouch{.type = Released, .position = position});
    }

    ASSERT_EQ(std::size(input.touchesPressed()), 2U);
    EXPECT_EQ(input.touchesPressed().front().position, first);
    EXPECT_EQ(input.touchesPressed().back().position, second);
    ASSERT_EQ(std::size(input.touchesReleased()), 2U);
    EXPECT_EQ(input.touchesReleased().front().position, first);
    EXPECT_EQ(input.touchesReleased().back().position, second);
}

UNIT_TEST(InputState, OnlyActiveContactsCanBeCanceledOrReleased)
{
    using enum EventTouch::Type;
    constexpr fungl::Point position{.x = 50, .y = 80};
    constexpr fungl::Point motion{.x = 2, .y = -1};
    constexpr float pressure = 0.5F;
    fungl::InputState input;
    input.handleEvent(EventTouch{.device = First});
    input.handleEvent(EventTouch{.device = Second});
    input.handleEvent(EventTouch{.device = First, .finger = 1});
    input.handleEvent(EventTouch{.type = Moved, .device = First, .delta = motion});
    input.handleEvent(EventTouch{.type = Canceled, .device = First, .position = position, .pressure = pressure});
    input.handleEvent(EventTouch{.type = Released, .device = First});
    input.handleEvent(EventTouch{.type = Released, .device = Second});
    input.handleEvent(EventTouch{.type = Canceled, .device = Second});
    EXPECT_TRUE(input.canceled(First, 0));
    EXPECT_FALSE(input.released(First, 0));
    EXPECT_TRUE(input.released(Second, 0));
    EXPECT_FALSE(input.canceled(Second, 0));
    ASSERT_EQ(std::size(input.touchesCanceled()), 1U);
    const auto& canceled = input.touchesCanceled().front();
    EXPECT_EQ(canceled.position, position);
    EXPECT_EQ(canceled.delta, motion);
    EXPECT_FLOAT_EQ(canceled.pressure, pressure);

    input.beginFrame();
    EXPECT_TRUE(input.touch(First, 1));
    EXPECT_TRUE(std::empty(input.touchesPressed()));
    EXPECT_TRUE(std::empty(input.touchesReleased()));
    EXPECT_TRUE(std::empty(input.touchesCanceled()));
}

UNIT_TEST(InputState, AccumulatesTouchMotionPerContact)
{
    using enum EventTouch::Type;
    constexpr fungl::Point motion{.x = 1.5F, .y = -2};
    constexpr fungl::Point total{.x = 3, .y = -4};
    fungl::InputState input;
    input.handleEvent(EventTouch{.device = First});
    input.handleEvent(EventTouch{.device = Second});
    input.handleEvent(EventTouch{.type = Moved, .device = First, .delta = motion});
    input.handleEvent(EventTouch{.type = Moved, .device = Second, .delta = motion});
    input.handleEvent(EventTouch{.type = Moved, .device = First, .delta = motion});
    const auto first = input.touch(First, 0);
    const auto second = input.touch(Second, 0);

    if (!first || !second)
    {
        FAIL() << "Expected an active contact on each device after motion";
    }

    EXPECT_EQ(first->delta, total);
    EXPECT_EQ(second->delta, motion);
}

UNIT_TEST(InputState, ClearingTouchDeltasPreservesContactStateAndPreviousSnapshots)
{
    using enum EventTouch::Type;
    constexpr fungl::Point position{.x = 35, .y = 28.5F};
    constexpr fungl::Point motion{.x = 1.5F, .y = -2};
    constexpr float pressure = 0.75F;
    fungl::InputState input;
    input.handleEvent(EventTouch{.device = First});
    input.handleEvent(EventTouch{.type = Moved, .device = First, .position = position, .delta = motion, .pressure = pressure});
    const auto previous = input.touch(First, 0);

    input.beginFrame();
    const auto next = input.touch(First, 0);

    if (!previous || !next)
    {
        FAIL() << "Expected the contact to stay active across frames";
    }

    EXPECT_EQ(next->position, position);
    EXPECT_FLOAT_EQ(next->pressure, pressure);
    EXPECT_EQ(next->delta, fungl::Point{});
    EXPECT_EQ(previous->delta, motion);
}

UNIT_TEST(InputState, RepeatedPressRestartsTouchAndMotionAfterFocusLossCannotRestoreIt)
{
    using enum EventTouch::Type;
    constexpr fungl::Point position{.x = 12, .y = 18};
    constexpr EventTouch motion{.type = Moved, .delta = {.x = 1}};
    fungl::InputState input;
    EXPECT_TRUE(std::empty(input.touches()));
    input.handleEvent(EventTouch{});
    input.handleEvent(motion);
    input.handleEvent(EventTouch{.position = position, .delta = {.y = 1}});
    ASSERT_EQ(std::size(input.touches()), 1U);
    EXPECT_EQ(std::size(input.touchesPressed()), 2U);
    EXPECT_EQ(input.touches().front().position, position);
    EXPECT_EQ(input.touches().front().delta, fungl::Point{});

    input.handleEvent(EventTouch{.finger = 1});
    input.handleEvent(EventTouch{.type = Released, .finger = 1});
    input.handleEvent(fungl::EventWindow{.type = fungl::EventWindow::Type::LostFocus});
    input.handleEvent(motion);
    EXPECT_TRUE(std::empty(input.touches()));
    EXPECT_FALSE(input.touch(0, 0));
    EXPECT_TRUE(std::empty(input.touchesPressed()));
    EXPECT_TRUE(std::empty(input.touchesReleased()));
    EXPECT_TRUE(std::empty(input.touchesCanceled()));
}

UNIT_TEST(InputState, SharedControlsStayHeldUntilTheLastDeviceReleasesThem)
{
    fungl::InputState input;
    input.handleEvent(EventKeyboard{.device = First, .key = Key::Space});
    input.handleEvent(EventMouse{.type = EventMouse::Type::ButtonPressed, .device = First, .button = MouseButton::Right});
    input.beginFrame();
    input.handleEvent(EventKeyboard{.device = Second, .key = Key::Space});
    input.handleEvent(EventMouse{.type = EventMouse::Type::ButtonPressed, .device = Second, .button = MouseButton::Right});
    input.handleEvent(EventKeyboard{.device = First, .type = EventKeyboard::Type::Released, .key = Key::Space});
    input.handleEvent(EventMouse{.type = EventMouse::Type::ButtonReleased, .device = First, .button = MouseButton::Right});
    EXPECT_TRUE(input.held(Key::Space));
    EXPECT_FALSE(input.pressed(Key::Space));
    EXPECT_FALSE(input.released(Key::Space));
    EXPECT_TRUE(input.held(MouseButton::Right));
    EXPECT_FALSE(input.pressed(MouseButton::Right));
    EXPECT_FALSE(input.released(MouseButton::Right));
    EXPECT_TRUE(std::ranges::equal(input.keysHeld(), std::array{Key::Space}));
    EXPECT_TRUE(std::ranges::equal(input.mouseButtonsHeld(), std::array{MouseButton::Right}));

    input.handleEvent(EventKeyboard{.device = Second, .type = EventKeyboard::Type::Released, .key = Key::Space});
    input.handleEvent(EventMouse{.type = EventMouse::Type::ButtonReleased, .device = Second, .button = MouseButton::Right});
    EXPECT_TRUE(input.released(Key::Space));
    EXPECT_TRUE(input.released(MouseButton::Right));
}

UNIT_TEST(InputState, HeldMouseButtonReleasesWhenRelativeModeChangesItsDevice)
{
    using enum EventMouse::Type;
    constexpr std::uint32_t outside = 0;

    for (const auto& [press, release] : {std::pair{outside, First}, std::pair{First, outside}})
    {
        fungl::InputState input;
        input.handleEvent(EventMouse{.type = ButtonPressed, .device = press, .button = MouseButton::Right});
        input.beginFrame();
        input.handleEvent(EventMouse{.type = ButtonReleased, .device = release, .button = MouseButton::Right});
        EXPECT_FALSE(input.held(MouseButton::Right));
        EXPECT_TRUE(input.released(MouseButton::Right));

        input.beginFrame();
        input.handleEvent(EventMouse{.type = ButtonPressed, .device = outside, .button = MouseButton::Right});
        EXPECT_TRUE(input.pressed(MouseButton::Right));
    }
}

UNIT_TEST(InputState, EveryReleaseEndsOneHoldOfItsButton)
{
    using enum EventMouse::Type;
    constexpr std::uint32_t touchMouse = 0xFFFFFFFF;

    // SDL ends one hold and reports device 0 when a release matches no press. That can also be the hold of a finger.
    for (const auto device : {First, touchMouse})
    {
        SCOPED_TRACE(device);
        fungl::InputState input;
        input.handleEvent(EventMouse{.type = ButtonPressed, .device = device, .button = MouseButton::Right});
        input.handleEvent(EventMouse{.type = ButtonPressed, .device = device, .button = MouseButton::Left});
        input.handleEvent(EventMouse{.type = ButtonPressed, .device = Second, .button = MouseButton::Left});
        input.handleEvent(EventMouse{.type = ButtonReleased, .device = 0, .button = MouseButton::Left});
        EXPECT_TRUE(input.held(MouseButton::Left));
        input.handleEvent(EventMouse{.type = ButtonReleased, .device = 0, .button = MouseButton::Left});
        EXPECT_FALSE(input.held(MouseButton::Left));
        EXPECT_TRUE(input.released(MouseButton::Left));
        EXPECT_TRUE(input.held(MouseButton::Right));
    }
}

UNIT_TEST(InputState, KeyReleasesWhenAnotherKeyboardReportsTheRelease)
{
    // SDL keeps one state per key, so the second keyboard's press is a repeat and its release is the only one.
    fungl::InputState input;
    input.handleEvent(EventKeyboard{.device = First, .key = Key::W});
    input.handleEvent(EventKeyboard{.device = Second, .key = Key::W, .repeat = true});
    input.beginFrame();
    input.handleEvent(EventKeyboard{.device = Second, .type = EventKeyboard::Type::Released, .key = Key::W});
    EXPECT_FALSE(input.held(Key::W));
    EXPECT_TRUE(input.released(Key::W));
}

UNIT_TEST(InputState, GamepadIdsSurviveFocusLossAndRemappingUntilDisconnect)
{
    using enum EventGamepad::Type;
    fungl::InputState input;
    EXPECT_TRUE(std::ranges::empty(input.gamepads()));
    input.handleEvent(EventGamepad{.type = Connected, .device = First});
    input.handleEvent(EventGamepad{.type = Connected, .device = Second});
    input.handleEvent(EventGamepad{.type = Remapped, .device = First});
    input.handleEvent(fungl::EventWindow{.type = fungl::EventWindow::Type::LostFocus});
    EXPECT_TRUE(std::ranges::equal(input.gamepads(), std::array{First, Second}));

    input.handleEvent(EventGamepad{.type = Disconnected, .device = First});
    input.handleEvent(EventGamepad{.type = ButtonReleased, .device = First, .button = Button::South});
    EXPECT_TRUE(std::ranges::equal(input.gamepads(), std::array{Second}));
}

UNIT_TEST(InputState, GamepadButtonListsAreIndependentAndEmptyForMissingDevices)
{
    using enum EventGamepad::Type;
    fungl::InputState input;
    input.handleEvent(EventGamepad{.type = ButtonPressed, .device = First, .button = Button::Start});
    input.handleEvent(EventGamepad{.type = ButtonPressed, .device = First, .button = Button::South});
    EXPECT_TRUE(std::empty(input.gamepadButtonsHeld(Second)));
    EXPECT_TRUE(std::empty(input.gamepadButtonsPressed(Second)));

    input.handleEvent(EventGamepad{.type = ButtonPressed, .device = Second, .button = Button::Start});
    input.handleEvent(EventGamepad{.type = ButtonReleased, .device = First, .button = Button::Start});
    EXPECT_TRUE(std::ranges::equal(input.gamepadButtonsHeld(First), std::array{Button::South}));
    EXPECT_TRUE(std::ranges::equal(input.gamepadButtonsPressed(First), std::array{Button::Start, Button::South}));
    EXPECT_TRUE(std::ranges::equal(input.gamepadButtonsReleased(First), std::array{Button::Start}));
    EXPECT_TRUE(std::ranges::equal(input.gamepadButtonsHeld(Second), std::array{Button::Start}));
    EXPECT_TRUE(std::empty(input.gamepadButtonsReleased(Second)));

    input.beginFrame();
    EXPECT_TRUE(std::ranges::equal(input.gamepadButtonsHeld(First), std::array{Button::South}));
    EXPECT_TRUE(std::empty(input.gamepadButtonsPressed(First)));
    EXPECT_TRUE(std::empty(input.gamepadButtonsReleased(First)));
}

UNIT_TEST(InputState, AxisListsOrderTheLatestValuesByActivationAndFirstChange)
{
    using enum EventGamepad::Type;
    constexpr GamepadAxisState trigger{.axis = Axis::RightTrigger, .value = 1};
    constexpr GamepadAxisState neutral{.axis = Axis::RightTrigger, .value = 0};
    constexpr GamepadAxisState stick{.axis = Axis::LeftX, .value = -1};
    fungl::InputState input;
    input.handleEvent(EventGamepad{.type = AxisMoved, .device = First, .axis = Axis::RightTrigger, .value = 1});
    input.handleEvent(EventGamepad{.type = AxisMoved, .device = First, .axis = Axis::LeftX, .value = -1});
    input.handleEvent(EventGamepad{.type = AxisMoved, .device = First, .axis = Axis::RightTrigger, .value = 0});
    EXPECT_TRUE(std::ranges::equal(input.gamepadAxesActive(First), std::array{stick}));
    EXPECT_TRUE(std::ranges::equal(input.gamepadAxesChanged(First), std::array{neutral, stick}));

    input.handleEvent(EventGamepad{.type = AxisMoved, .device = First, .axis = Axis::RightTrigger, .value = 1});
    EXPECT_TRUE(std::ranges::equal(input.gamepadAxesActive(First), std::array{stick, trigger}));
    EXPECT_TRUE(std::ranges::equal(input.gamepadAxesChanged(First), std::array{trigger, stick}));
}

UNIT_TEST(InputState, AxisChangesIgnoreDuplicatesAndKeepRoundTrips)
{
    using enum EventGamepad::Type;
    constexpr GamepadAxisState stick{.axis = Axis::LeftY, .value = 0.5F};
    constexpr EventGamepad tilt{.type = AxisMoved, .device = First, .axis = stick.axis, .value = stick.value};
    fungl::InputState input;
    input.handleEvent(tilt);
    EXPECT_TRUE(std::empty(input.gamepadAxesActive(Second)));
    EXPECT_TRUE(std::empty(input.gamepadAxesChanged(Second)));

    input.beginFrame();
    input.handleEvent(tilt);
    input.handleEvent(EventGamepad{.type = AxisMoved, .device = First, .axis = Axis::RightY, .value = 0});
    EXPECT_TRUE(std::ranges::equal(input.gamepadAxesActive(First), std::array{stick}));
    EXPECT_TRUE(std::empty(input.gamepadAxesChanged(First)));

    input.handleEvent(EventGamepad{.type = AxisMoved, .device = First, .axis = Axis::LeftY, .value = -1});
    input.handleEvent(tilt);
    EXPECT_TRUE(std::ranges::equal(input.gamepadAxesChanged(First), std::array{stick}));
}

UNIT_TEST(InputState, StickDeadZoneUsesBothAxesAndPreservesDiagonalDirection)
{
    using enum EventGamepad::Type;
    constexpr GamepadDeadZones zones{.leftStick = 0.5F};
    constexpr float tilt = 0.375F;
    constexpr fungl::Point expected{.x = 0.15F, .y = -0.2F};
    fungl::InputState input;
    ASSERT_TRUE(input.setGamepadDeadZones(zones));
    input.handleEvent(EventGamepad{.type = AxisMoved, .device = First, .axis = Axis::LeftX, .value = tilt});
    EXPECT_TRUE(std::empty(input.gamepadAxesActive(First)));
    EXPECT_TRUE(std::empty(input.gamepadAxesChanged(First)));

    // The diagonal has length 0.625, one quarter of the way past the dead zone.
    input.handleEvent(EventGamepad{.type = AxisMoved, .device = First, .axis = Axis::LeftY, .value = -zones.leftStick});
    EXPECT_FLOAT_EQ(input.axis(First, Axis::LeftX), expected.x);
    EXPECT_FLOAT_EQ(input.axis(First, Axis::LeftY), expected.y);
    EXPECT_EQ(std::size(input.gamepadAxesActive(First)), 2U);
    EXPECT_EQ(std::size(input.gamepadAxesChanged(First)), 2U);

    input.beginFrame();
    input.handleEvent(EventGamepad{.type = AxisMoved, .device = First, .axis = Axis::LeftX, .value = 0});
    EXPECT_TRUE(std::empty(input.gamepadAxesActive(First)));
    EXPECT_EQ(std::size(input.gamepadAxesChanged(First)), 2U);
    EXPECT_FLOAT_EQ(input.axis(First, Axis::LeftY), 0);
}

UNIT_TEST(InputState, TriggerDeadZonesRescaleEachSideIndependently)
{
    using enum EventGamepad::Type;
    constexpr GamepadDeadZones zones{.leftTrigger = 0.5F, .rightTrigger = 0.25F};
    constexpr float travel = 0.625F;
    constexpr GamepadAxisState left{.axis = Axis::LeftTrigger, .value = 0.25F};
    constexpr GamepadAxisState right{.axis = Axis::RightTrigger, .value = 0.5F};
    fungl::InputState input;
    ASSERT_TRUE(input.setGamepadDeadZones(zones));
    input.handleEvent(EventGamepad{.type = AxisMoved, .device = First, .axis = left.axis, .value = zones.leftTrigger});
    input.handleEvent(EventGamepad{.type = AxisMoved, .device = First, .axis = right.axis, .value = zones.rightTrigger});
    EXPECT_TRUE(std::empty(input.gamepadAxesChanged(First)));

    input.handleEvent(EventGamepad{.type = AxisMoved, .device = First, .axis = left.axis, .value = travel});
    input.handleEvent(EventGamepad{.type = AxisMoved, .device = First, .axis = right.axis, .value = travel});
    EXPECT_TRUE(std::ranges::equal(input.gamepadAxesActive(First), std::array{left, right}));
    EXPECT_TRUE(std::ranges::equal(input.gamepadAxesChanged(First), std::array{left, right}));
    input.handleEvent(EventGamepad{.type = AxisMoved, .device = First, .axis = right.axis, .value = 1});
    EXPECT_FLOAT_EQ(input.axis(First, right.axis), 1);
}

UNIT_TEST(InputState, ChangingDeadZonesReevaluatesRawReadingsOnEveryGamepad)
{
    using enum EventGamepad::Type;
    constexpr GamepadDeadZones zones{.rightStick = 0.5F};
    constexpr float diagonal = std::numbers::sqrt2_v<float> / 2;
    constexpr GamepadAxisState drift{.axis = Axis::RightX, .value = 0.25F};
    constexpr GamepadAxisState neutral{.axis = Axis::RightX, .value = 0};
    fungl::InputState input;
    EXPECT_EQ(input.getGamepadDeadZones(), GamepadDeadZones{});
    input.handleEvent(EventGamepad{.type = AxisMoved, .device = First, .axis = drift.axis, .value = drift.value});
    input.handleEvent(EventGamepad{.type = AxisMoved, .device = Second, .axis = Axis::RightX, .value = 1});
    input.handleEvent(EventGamepad{.type = AxisMoved, .device = Second, .axis = Axis::RightY, .value = -1});
    EXPECT_FLOAT_EQ(input.axis(Second, Axis::RightX), 1);

    input.beginFrame();
    ASSERT_TRUE(input.setGamepadDeadZones(zones));
    EXPECT_TRUE(std::empty(input.gamepadAxesActive(First)));
    EXPECT_TRUE(std::ranges::equal(input.gamepadAxesChanged(First), std::array{neutral}));
    EXPECT_FLOAT_EQ(input.axis(Second, Axis::RightX), diagonal);
    EXPECT_FLOAT_EQ(input.axis(Second, Axis::RightY), -diagonal);

    input.beginFrame();
    ASSERT_TRUE(input.setGamepadDeadZones({}));
    EXPECT_TRUE(std::ranges::equal(input.gamepadAxesChanged(First), std::array{drift}));
    EXPECT_FLOAT_EQ(input.axis(Second, Axis::RightY), -1);
}

UNIT_TEST(InputState, InvalidDeadZonesPreserveSettingsAndReadings)
{
    constexpr GamepadDeadZones zones{.leftTrigger = 0.5F};
    constexpr float travel = 0.75F;
    constexpr float filtered = 0.5F;
    constexpr std::array invalid{GamepadDeadZones{.leftStick = -1}, GamepadDeadZones{.rightStick = 1},
                                 GamepadDeadZones{.leftTrigger = std::numeric_limits<float>::infinity()},
                                 GamepadDeadZones{.rightTrigger = std::numeric_limits<float>::quiet_NaN()}};
    fungl::InputState input;
    ASSERT_TRUE(input.setGamepadDeadZones(zones));
    input.handleEvent(EventGamepad{.type = EventGamepad::Type::AxisMoved, .device = First, .axis = Axis::LeftTrigger, .value = travel});
    input.beginFrame();

    for (const auto& settings : invalid)
    {
        const auto result = input.setGamepadDeadZones(settings);
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, fungl::ErrorCode::InvalidOperation);
    }

    EXPECT_EQ(input.getGamepadDeadZones(), zones);
    EXPECT_FLOAT_EQ(input.axis(First, Axis::LeftTrigger), filtered);
    EXPECT_TRUE(std::empty(input.gamepadAxesChanged(First)));
}

UNIT_TEST(InputState, ZeroDeadZoneOverrideKeepsRawReadingsUntilCleared)
{
    using enum EventGamepad::Type;
    constexpr GamepadAxisState raw{.axis = Axis::RightTrigger, .value = 0.75F};
    constexpr GamepadAxisState filtered{.axis = Axis::RightTrigger, .value = 0.5F};
    constexpr GamepadDeadZones defaults{.rightTrigger = 0.5F};
    fungl::InputState input;
    ASSERT_TRUE(input.setGamepadDeadZones({.rightTrigger = raw.value}));
    input.handleEvent(EventGamepad{.type = AxisMoved, .device = First, .axis = raw.axis, .value = raw.value});
    input.handleEvent(EventGamepad{.type = AxisMoved, .device = Second, .axis = raw.axis, .value = raw.value});
    ASSERT_TRUE(input.setGamepadDeadZones(First, {}));
    EXPECT_TRUE(std::ranges::equal(input.gamepadAxesActive(First), std::array{raw}));
    EXPECT_TRUE(std::ranges::equal(input.gamepadAxesChanged(First), std::array{raw}));

    input.beginFrame();
    ASSERT_TRUE(input.setGamepadDeadZones(defaults));
    EXPECT_EQ(input.getGamepadDeadZones(First), GamepadDeadZones{});
    EXPECT_FLOAT_EQ(input.axis(First, raw.axis), raw.value);
    EXPECT_TRUE(std::empty(input.gamepadAxesChanged(First)));
    EXPECT_TRUE(std::ranges::equal(input.gamepadAxesChanged(Second), std::array{filtered}));

    input.clearGamepadDeadZones(First);
    EXPECT_EQ(input.getGamepadDeadZones(First), defaults);
    EXPECT_TRUE(std::ranges::equal(input.gamepadAxesActive(First), std::array{filtered}));
    EXPECT_TRUE(std::ranges::equal(input.gamepadAxesChanged(First), std::array{filtered}));
}

UNIT_TEST(InputState, DeadZoneOverrideCanPrecedeConnectionAndExpiresOnDisconnect)
{
    using enum EventGamepad::Type;
    constexpr GamepadDeadZones defaults{.leftStick = 0.5F};
    constexpr GamepadDeadZones custom{.rightStick = 0.25F};
    constexpr EventGamepad tilt{.type = AxisMoved, .device = First, .axis = Axis::LeftX, .value = 0.25F};
    fungl::InputState input;
    ASSERT_TRUE(input.setGamepadDeadZones(defaults));
    ASSERT_TRUE(input.setGamepadDeadZones(First, custom));
    EXPECT_TRUE(std::ranges::empty(input.gamepads()));
    EXPECT_TRUE(input.hasGamepadDeadZoneOverride(First));
    EXPECT_FALSE(input.hasGamepadDeadZoneOverride(Second));
    EXPECT_EQ(input.getGamepadDeadZones(First), custom);
    EXPECT_EQ(input.getGamepadDeadZones(Second), defaults);
    input.handleEvent(EventGamepad{.type = Connected, .device = First});
    input.handleEvent(fungl::EventWindow{.type = fungl::EventWindow::Type::LostFocus});
    input.handleEvent(EventGamepad{.type = Remapped, .device = First});
    input.handleEvent(tilt);
    EXPECT_EQ(input.getGamepadDeadZones(First), custom);
    EXPECT_FLOAT_EQ(input.axis(First, tilt.axis), tilt.value);

    input.handleEvent(EventGamepad{.type = Disconnected, .device = First});
    EXPECT_FALSE(input.hasGamepadDeadZoneOverride(First));
    EXPECT_EQ(input.getGamepadDeadZones(First), defaults);
    input.handleEvent(EventGamepad{.type = Connected, .device = First});
    input.handleEvent(tilt);
    EXPECT_FLOAT_EQ(input.axis(First, tilt.axis), 0);
}

UNIT_TEST(InputState, ReplacingOneOverrideLeavesOtherGamepadsIndependent)
{
    constexpr GamepadDeadZones custom{.leftTrigger = 0.5F};
    constexpr EventGamepad squeeze{.type = EventGamepad::Type::AxisMoved, .device = First, .axis = Axis::LeftTrigger, .value = 0.25F};
    fungl::InputState input;
    ASSERT_TRUE(input.setGamepadDeadZones(First, {}));
    EXPECT_TRUE(input.hasGamepadDeadZoneOverride(First));
    ASSERT_TRUE(input.setGamepadDeadZones(Second, custom));
    input.handleEvent(squeeze);
    input.beginFrame();

    ASSERT_TRUE(input.setGamepadDeadZones(First, custom));
    EXPECT_FLOAT_EQ(input.axis(First, squeeze.axis), 0);
    EXPECT_TRUE(std::empty(input.gamepadAxesActive(First)));
    EXPECT_EQ(std::size(input.gamepadAxesChanged(First)), 1);
    input.clearGamepadDeadZones(First);
    EXPECT_FALSE(input.hasGamepadDeadZoneOverride(First));
    EXPECT_FLOAT_EQ(input.axis(First, squeeze.axis), squeeze.value);
    EXPECT_EQ(input.getGamepadDeadZones(Second), custom);
}

UNIT_TEST(InputState, InvalidDeadZoneOverridePreservesEffectiveSettingsAndReadings)
{
    constexpr GamepadDeadZones custom{.leftStick = 0.5F};
    constexpr EventGamepad tilt{.type = EventGamepad::Type::AxisMoved, .device = First, .axis = Axis::LeftX, .value = 0.75F};
    constexpr float filtered = 0.5F;
    fungl::InputState input;
    ASSERT_TRUE(input.setGamepadDeadZones(First, custom));
    input.handleEvent(tilt);
    input.beginFrame();
    const auto result = input.setGamepadDeadZones(First, {.rightTrigger = 1});
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, fungl::ErrorCode::InvalidOperation);
    EXPECT_EQ(input.getGamepadDeadZones(First), custom);
    EXPECT_EQ(input.getGamepadDeadZones(), GamepadDeadZones{});
    EXPECT_FLOAT_EQ(input.axis(First, tilt.axis), filtered);
    EXPECT_TRUE(std::empty(input.gamepadAxesChanged(First)));
}

UNIT_TEST(InputState, TracksButtonsAndLatestAxesIndependentlyForEachGamepad)
{
    using enum EventGamepad::Type;
    constexpr float halfTravel = 0.5F;
    fungl::InputState input;
    input.handleEvent(EventGamepad{.type = ButtonPressed, .device = First, .button = Button::South});
    input.handleEvent(EventGamepad{.type = AxisMoved, .device = First, .axis = Axis::LeftX, .value = 1});
    input.handleEvent(EventGamepad{.type = AxisMoved, .device = First, .axis = Axis::LeftX, .value = -1});
    input.handleEvent(EventGamepad{.type = AxisMoved, .device = Second, .axis = Axis::RightTrigger, .value = halfTravel});
    EXPECT_TRUE(input.pressed(First, Button::South));
    EXPECT_FALSE(input.pressed(Second, Button::South));

    input.beginFrame();
    EXPECT_TRUE(input.held(First, Button::South));
    EXPECT_FALSE(input.pressed(First, Button::South));
    EXPECT_FLOAT_EQ(input.axis(First, Axis::LeftX), -1);
    EXPECT_FLOAT_EQ(input.axis(Second, Axis::LeftX), 0);
    EXPECT_FLOAT_EQ(input.axis(Second, Axis::RightTrigger), halfTravel);

    input.handleEvent(EventGamepad{.type = ButtonReleased, .device = First, .button = Button::South});
    EXPECT_FALSE(input.held(First, Button::South));
    EXPECT_TRUE(input.released(First, Button::South));
    input.beginFrame();
    EXPECT_FALSE(input.released(First, Button::South));
}

namespace
{
    auto CheckAxisListsAfterReset(const fungl::InputState& input, GamepadAxisState stick) -> void
    {
        EXPECT_TRUE(std::empty(input.gamepadAxesActive(First)));
        EXPECT_TRUE(std::empty(input.gamepadAxesChanged(First)));
        EXPECT_TRUE(std::ranges::equal(input.gamepadAxesActive(Second), std::array{stick}));
        EXPECT_TRUE(std::ranges::equal(input.gamepadAxesChanged(Second), std::array{stick}));
    }

    auto CheckGamepadReset(EventGamepad::Type type) -> void
    {
        using enum EventGamepad::Type;
        constexpr GamepadAxisState stick{.axis = Axis::RightY, .value = 1};
        fungl::InputState input;

        for (const auto device : {First, Second})
        {
            input.handleEvent(EventGamepad{.type = ButtonPressed, .device = device, .button = Button::Misc6});
            input.handleEvent(EventGamepad{.type = AxisMoved, .device = device, .axis = stick.axis, .value = stick.value});
        }

        input.handleEvent(EventGamepad{.type = type, .device = First});
        EXPECT_FALSE(input.held(First, Button::Misc6));
        EXPECT_FALSE(input.pressed(First, Button::Misc6));
        EXPECT_FALSE(input.released(First, Button::Misc6));
        EXPECT_FLOAT_EQ(input.axis(First, Axis::RightY), 0);
        EXPECT_TRUE(input.held(Second, Button::Misc6));
        EXPECT_FLOAT_EQ(input.axis(Second, Axis::RightY), 1);
        CheckAxisListsAfterReset(input, stick);
    }
}

UNIT_TEST(InputState, DisconnectAndRemapClearOnlyTheAffectedGamepad)
{
    CheckGamepadReset(EventGamepad::Type::Disconnected);
    CheckGamepadReset(EventGamepad::Type::Remapped);
}

UNIT_TEST(InputState, RestoringHeldControlsSkipsTransitionsAndAcceptsReleasesFromAnyDevice)
{
    fungl::InputState snapshot;
    snapshot.handleEvent(EventKeyboard{.key = Key::W});
    snapshot.handleEvent(EventKeyboard{.key = Key::Space});
    snapshot.handleEvent(EventMouse{.type = EventMouse::Type::ButtonPressed, .button = MouseButton::Left});
    snapshot.handleEvent(EventMouse{.type = EventMouse::Type::Moved, .delta = {.x = 1, .y = 2}});
    snapshot.handleEvent(EventTouch{.type = EventTouch::Type::Pressed, .device = First, .finger = Second});

    fungl::InputState input;
    constexpr fungl::Point position{.x = 10, .y = 20};
    input.handleEvent(EventMouse{.type = EventMouse::Type::Moved, .position = position});
    input.handleEvent(fungl::EventWindow{.type = fungl::EventWindow::Type::LostFocus});
    input.restoreHeld(snapshot);
    EXPECT_TRUE(input.held(Key::W));
    EXPECT_TRUE(input.held(Key::Space));
    EXPECT_TRUE(input.held(MouseButton::Left));
    EXPECT_TRUE(std::empty(input.keysPressed()));
    EXPECT_TRUE(std::empty(input.keysReleased()));
    EXPECT_TRUE(std::empty(input.mouseButtonsPressed()));
    EXPECT_TRUE(std::empty(input.mouseButtonsReleased()));
    EXPECT_EQ(input.mousePosition(), position);
    EXPECT_EQ(input.mouseDelta(), fungl::Point{});
    EXPECT_TRUE(std::empty(input.touches()));

    input.beginFrame();
    input.handleEvent(EventKeyboard{.device = First, .key = Key::Space, .repeat = true});
    EXPECT_FALSE(input.pressed(Key::Space));
    input.handleEvent(EventKeyboard{.device = First, .type = EventKeyboard::Type::Released, .key = Key::Space});
    input.handleEvent(EventMouse{.type = EventMouse::Type::ButtonReleased, .device = Second, .button = MouseButton::Left});
    EXPECT_TRUE(input.released(Key::Space));
    EXPECT_FALSE(input.held(Key::Space));
    EXPECT_TRUE(input.released(MouseButton::Left));
    EXPECT_FALSE(input.held(MouseButton::Left));
    input.handleEvent(EventKeyboard{.device = Second, .key = Key::Space});
    EXPECT_TRUE(input.pressed(Key::Space));
}

UNIT_TEST(InputState, AnotherReleaseEndsOnlyTheRestoredHold)
{
    fungl::InputState snapshot;
    snapshot.handleEvent(EventKeyboard{.key = Key::W});
    snapshot.handleEvent(EventMouse{.type = EventMouse::Type::ButtonPressed, .button = MouseButton::Left});
    fungl::InputState input;
    input.restoreHeld(snapshot);
    input.handleEvent(EventKeyboard{.device = Second, .key = Key::W});
    input.handleEvent(EventMouse{.type = EventMouse::Type::ButtonPressed, .device = Second, .button = MouseButton::Left});
    input.handleEvent(EventKeyboard{.device = First, .type = EventKeyboard::Type::Released, .key = Key::W});
    input.handleEvent(EventMouse{.type = EventMouse::Type::ButtonReleased, .device = First, .button = MouseButton::Left});
    EXPECT_TRUE(input.held(Key::W));
    EXPECT_TRUE(input.held(MouseButton::Left));
    input.handleEvent(EventKeyboard{.device = Second, .type = EventKeyboard::Type::Released, .key = Key::W});
    input.handleEvent(EventMouse{.type = EventMouse::Type::ButtonReleased, .device = Second, .button = MouseButton::Left});
    EXPECT_FALSE(input.held(Key::W));
    EXPECT_FALSE(input.held(MouseButton::Left));
}

UNIT_TEST(InputState, RestoringUsesConnectedDevicesAndTheirOwnDeadZones)
{
    using enum EventGamepad::Type;
    fungl::InputState snapshot;
    constexpr float tilt = 0.5F;
    ASSERT_TRUE(snapshot.setGamepadDeadZones({.leftStick = 0.75F}));
    snapshot.handleEvent(EventGamepad{.type = AxisMoved, .device = First, .axis = Axis::LeftX, .value = tilt});
    snapshot.handleEvent(EventGamepad{.type = ButtonPressed, .device = First, .button = Button::Start});
    snapshot.handleEvent(EventGamepad{.type = ButtonPressed, .device = Second, .button = Button::South});

    fungl::InputState input;
    input.handleEvent(EventGamepad{.type = Connected, .device = First});
    ASSERT_TRUE(input.setGamepadDeadZones(First, {.leftStick = 0.25F}));
    input.restoreHeld(snapshot);
    EXPECT_TRUE(input.held(First, Button::Start));
    EXPECT_FALSE(input.held(Second, Button::South));
    EXPECT_TRUE(std::ranges::equal(input.gamepads(), std::array{First}));
    EXPECT_TRUE(std::empty(input.gamepadButtonsPressed(First)));
    EXPECT_TRUE(std::empty(input.gamepadButtonsReleased(First)));
    EXPECT_FLOAT_EQ(input.axis(First, Axis::LeftX), 1.0F / 3);
    EXPECT_EQ(std::size(input.gamepadAxesActive(First)), 1U);
    EXPECT_TRUE(std::empty(input.gamepadAxesChanged(First)));

    input.clearGamepadDeadZones(First);
    EXPECT_FLOAT_EQ(input.axis(First, Axis::LeftX), tilt);
    input.beginFrame();
    input.restoreHeld({});
    EXPECT_FALSE(input.held(First, Button::Start));
    EXPECT_TRUE(std::empty(input.gamepadButtonsReleased(First)));
    EXPECT_TRUE(std::empty(input.gamepadAxesActive(First)));
    EXPECT_TRUE(std::empty(input.gamepadAxesChanged(First)));
}

UNIT_TEST(InputState, FocusLossClearsHeldButtonsTransitionsAndAxes)
{
    fungl::InputState input;
    input.handleEvent(EventKeyboard{.key = Key::MediaPreviousTrack});
    input.handleEvent(EventMouse{.type = EventMouse::Type::ButtonPressed, .button = MouseButton::Left});
    input.handleEvent(EventMouse{.type = EventMouse::Type::ButtonPressed, .button = MouseButton::Right});
    input.handleEvent(EventMouse{.type = EventMouse::Type::ButtonReleased, .button = MouseButton::Right});
    input.handleEvent(EventGamepad{.type = EventGamepad::Type::ButtonPressed, .device = First, .button = Button::Start});
    input.handleEvent(EventGamepad{.type = EventGamepad::Type::AxisMoved, .device = First, .axis = Axis::LeftX, .value = -1});
    ASSERT_TRUE(input.held(Key::MediaPreviousTrack));

    input.handleEvent(fungl::EventWindow{.type = fungl::EventWindow::Type::LostFocus});
    EXPECT_FALSE(input.held(Key::MediaPreviousTrack));
    EXPECT_FALSE(input.pressed(Key::MediaPreviousTrack));
    EXPECT_FALSE(input.released(Key::MediaPreviousTrack));
    EXPECT_FALSE(input.held(MouseButton::Left));
    EXPECT_FALSE(input.released(MouseButton::Right));
    EXPECT_FALSE(input.held(First, Button::Start));
    EXPECT_FALSE(input.pressed(First, Button::Start));
    EXPECT_FLOAT_EQ(input.axis(First, Axis::LeftX), 0);
    EXPECT_TRUE(std::empty(input.gamepadAxesActive(First)));
    EXPECT_TRUE(std::empty(input.gamepadAxesChanged(First)));
}

namespace
{
    auto CheckInvalidControl(fungl::InputState& input, std::uint8_t code) -> void
    {
        const auto key = static_cast<Key>(code);
        const auto mouse = static_cast<MouseButton>(code);
        const auto button = static_cast<Button>(code);
        const auto axis = static_cast<Axis>(code);
        input.handleEvent(EventKeyboard{.key = key});
        input.handleEvent(EventMouse{.type = EventMouse::Type::ButtonPressed, .button = mouse});
        input.handleEvent(EventGamepad{.type = EventGamepad::Type::ButtonPressed, .device = First, .button = button});
        input.handleEvent(EventGamepad{.type = EventGamepad::Type::AxisMoved, .device = First, .axis = axis, .value = 1});
        EXPECT_FALSE(input.held(key));
        EXPECT_FALSE(input.pressed(mouse));
        EXPECT_FALSE(input.held(First, button));
        EXPECT_FLOAT_EQ(input.axis(First, axis), 0);
    }
}

UNIT_TEST(InputState, UnknownAndOutOfRangeControlsRemainNeutral)
{
    fungl::InputState input;
    CheckInvalidControl(input, 0);
    CheckInvalidControl(input, std::numeric_limits<std::uint8_t>::max());
    EXPECT_TRUE(std::empty(input.keysHeld()));
    EXPECT_TRUE(std::empty(input.mouseButtonsPressed()));
    EXPECT_TRUE(std::empty(input.gamepadButtonsHeld(First)));
    EXPECT_TRUE(std::empty(input.gamepadAxesActive(First)));
    EXPECT_TRUE(std::empty(input.gamepadAxesChanged(First)));
}
