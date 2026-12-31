#include "Test.h"

#include "../example/instrumentpanel/PanelInput.h"

namespace
{
    using Keyboard = fungl::EventKeyboard;
    using Key = Keyboard::Key;
    using Mouse = fungl::EventMouse;
    using Touch = fungl::EventTouch;
    using Window = fungl::EventWindow::Type;
    using Control = panel::PanelControl;
    using panel::Portal;

    constexpr fungl::Size Wide{.width = 1184, .height = 680};
    constexpr fungl::Point Title{.x = 100, .y = 104};
    constexpr fungl::Point Drop{.x = 440, .y = 115};
    constexpr fungl::Point Flight{.x = 882, .y = 368};
    constexpr fungl::Point Radar{.x = 302, .y = 368};
    constexpr fungl::Point Pause{.x = 992, .y = 32};
    constexpr fungl::Point Reset{.x = 1109, .y = 32};
    constexpr Mouse Grab{.type = Mouse::Type::ButtonPressed, .position = Title, .button = Mouse::Button::Left};
    constexpr Mouse PressPause{.type = Mouse::Type::ButtonPressed, .position = Pause, .button = Mouse::Button::Left};
    constexpr Mouse ReleasePause{.type = Mouse::Type::ButtonReleased, .position = Pause, .button = Mouse::Button::Left};
    constexpr Keyboard BackTab{.key = Key::Tab, .modifiers = {Keyboard::Modifiers::Shift, Keyboard::Modifiers::CapsLock}};

    auto ExpectSuccess(const std::expected<void, fungl::Error>& result) -> void
    {
        EXPECT_TRUE(result) << result.error().message;
    }

    auto ExpectActivation(Key key) -> void
    {
        SCOPED_TRACE(static_cast<int>(key));
        panel::InstrumentPanel instruments;
        panel::PanelInput input;
        ExpectSuccess(input.keyboard(instruments, BackTab, Wide));
        ExpectSuccess(input.keyboard(instruments, {.key = key}, Wide));
        ExpectSuccess(input.keyboard(instruments, {.key = key, .repeat = true}, Wide));
        EXPECT_TRUE(instruments.state(Control::Automatic).pressed);
        EXPECT_TRUE(instruments.automatic());

        const auto release = Keyboard{.type = Keyboard::Type::Released, .key = key};
        ExpectSuccess(input.keyboard(instruments, release, Wide));
        EXPECT_FALSE(instruments.state(Control::Automatic).pressed);
        ASSERT_FALSE(instruments.automatic());
        ExpectSuccess(input.keyboard(instruments, release, Wide));
        EXPECT_FALSE(instruments.automatic());
        EXPECT_FALSE(instruments.paused());
    }
}

UNIT_TEST(PanelInput, MouseCaptureUsesTheInitiatingButtonAndDeviceAndIncludesTheReleasePosition)
{
    panel::InstrumentPanel instruments;
    panel::PanelInput input;
    const auto initial = instruments.layout(Wide).bounds(Portal::Radar);
    ExpectSuccess(input.mouse(instruments, Grab, Wide));
    ExpectSuccess(input.mouse(instruments, {.type = Mouse::Type::Moved, .device = 1, .position = Drop}, Wide));
    ExpectSuccess(
        input.mouse(instruments, {.type = Mouse::Type::ButtonReleased, .device = 1, .position = Drop, .button = Mouse::Button::Left}, Wide));
    ExpectSuccess(input.mouse(instruments, {.type = Mouse::Type::ButtonReleased, .position = Drop, .button = Mouse::Button::Right}, Wide));
    ExpectSuccess(input.touch(instruments, {.type = Touch::Type::Pressed, .position = Flight}, Wide));
    ExpectSuccess(input.touch(instruments, {.type = Touch::Type::Released, .position = Flight}, Wide));
    EXPECT_EQ(instruments.layout(Wide).bounds(Portal::Radar), initial);
    EXPECT_TRUE(instruments.automatic());
    ExpectSuccess(input.mouse(instruments, {.type = Mouse::Type::ButtonReleased, .position = Drop, .button = Mouse::Button::Left}, Wide));
    EXPECT_NE(instruments.layout(Wide).bounds(Portal::Radar), initial);
}

UNIT_TEST(PanelInput, OnlyTheCapturedFingerOnTheSameDeviceCanMoveOrReleaseThePortal)
{
    panel::InstrumentPanel instruments;
    panel::PanelInput input;
    const auto initial = instruments.layout(Wide).bounds(Portal::Radar);
    ExpectSuccess(input.touch(instruments, {.type = Touch::Type::Pressed, .position = Title}, Wide));
    ExpectSuccess(input.touch(instruments, {.type = Touch::Type::Pressed, .finger = 1, .position = Flight}, Wide));
    ExpectSuccess(input.touch(instruments, {.type = Touch::Type::Moved, .device = 1, .position = Drop}, Wide));
    ExpectSuccess(input.touch(instruments, {.type = Touch::Type::Released, .finger = 1, .position = Drop}, Wide));
    ExpectSuccess(input.mouse(instruments, {.type = Mouse::Type::ButtonPressed, .position = Flight, .button = Mouse::Button::Left}, Wide));
    ExpectSuccess(input.mouse(instruments, {.type = Mouse::Type::WheelScrolled, .position = Radar, .delta = {.y = 1}}, Wide));
    ExpectSuccess(input.keyboard(instruments, {.key = Key::Tab}, Wide));
    EXPECT_EQ(instruments.focused(), Control::None);
    EXPECT_EQ(instruments.front(), Portal::Radar);
    EXPECT_EQ(instruments.layout(Wide).bounds(Portal::Radar), initial);
    EXPECT_TRUE(instruments.automatic());
    EXPECT_EQ(instruments.range(), 40);
    ExpectSuccess(input.touch(instruments, {.type = Touch::Type::Released, .position = Drop}, Wide));
    EXPECT_NE(instruments.layout(Wide).bounds(Portal::Radar), initial);
    ExpectSuccess(input.keyboard(instruments, {.key = Key::P}, Wide));
    EXPECT_EQ(instruments.front(), Portal::Flight);
}

UNIT_TEST(PanelInput, CancelingTouchRestoresTheLayoutAndAllowsMouseInput)
{
    panel::InstrumentPanel instruments;
    panel::PanelInput input;
    const auto initial = instruments.layout(Wide).bounds(Portal::Radar);
    ExpectSuccess(input.touch(instruments, {.type = Touch::Type::Pressed, .position = Title}, Wide));
    ExpectSuccess(input.touch(instruments, {.type = Touch::Type::Moved, .position = Drop}, Wide));
    ASSERT_NE(instruments.layout(Wide).bounds(Portal::Radar), initial);
    ExpectSuccess(input.touch(instruments, {.type = Touch::Type::Canceled, .position = Drop}, Wide));
    ExpectSuccess(input.touch(instruments, {.type = Touch::Type::Released, .position = Drop}, Wide));
    EXPECT_EQ(instruments.layout(Wide).bounds(Portal::Radar), initial);
    ExpectSuccess(input.mouse(instruments, {.type = Mouse::Type::WheelScrolled, .position = Radar, .delta = {.y = 1}}, Wide));
    EXPECT_EQ(instruments.range(), 20);
}

UNIT_TEST(PanelInput, WindowChangesCancelTheDragAndDiscardALateRelease)
{
    for (const auto change : {Window::LostFocus, Window::Resized, Window::Hidden, Window::Minimized})
    {
        SCOPED_TRACE(static_cast<int>(change));
        panel::InstrumentPanel instruments;
        panel::PanelInput input;
        const auto initial = instruments.layout(Wide).bounds(Portal::Radar);
        ExpectSuccess(input.mouse(instruments, Grab, Wide));
        ExpectSuccess(input.mouse(instruments, {.type = Mouse::Type::Moved, .position = Drop}, Wide));
        ASSERT_NE(instruments.layout(Wide).bounds(Portal::Radar), initial);
        input.window(instruments, change);
        ExpectSuccess(input.mouse(instruments, {.type = Mouse::Type::ButtonReleased, .position = Drop, .button = Mouse::Button::Left}, Wide));
        EXPECT_EQ(instruments.layout(Wide).bounds(Portal::Radar), initial);
        ExpectSuccess(input.touch(instruments, {.type = Touch::Type::Pressed, .position = Flight}, Wide));
        EXPECT_FALSE(instruments.automatic());
    }
}

UNIT_TEST(PanelInput, EscapeAbortsTheDragAndSyntheticEventsCannotAcquireCapture)
{
    panel::InstrumentPanel instruments;
    panel::PanelInput input;
    const auto initial = instruments.layout(Wide).bounds(Portal::Radar);
    ExpectSuccess(input.mouse(instruments, Grab, Wide));
    ExpectSuccess(input.mouse(instruments, {.type = Mouse::Type::Moved, .position = Drop}, Wide));
    ExpectSuccess(input.keyboard(instruments, {.key = Key::Escape}, Wide));
    EXPECT_EQ(instruments.layout(Wide).bounds(Portal::Radar), initial);
    ExpectSuccess(
        input.mouse(instruments, {.type = Mouse::Type::ButtonPressed, .position = Flight, .button = Mouse::Button::Left, .synthetic = true}, Wide));
    ExpectSuccess(input.touch(instruments, {.type = Touch::Type::Pressed, .position = Flight, .synthetic = true}, Wide));
    EXPECT_TRUE(instruments.automatic());
    ExpectSuccess(input.touch(instruments, {.type = Touch::Type::Pressed, .position = Flight}, Wide));
    EXPECT_FALSE(instruments.automatic());
}

UNIT_TEST(PanelInput, TabWrapsInBothDirectionsWithoutChangingTheSavedLayout)
{
    panel::InstrumentPanel instruments;
    panel::PanelInput input;
    const auto saved = instruments.settings();
    constexpr std::array order{Control::Tile,    Control::Pause,   Control::Reset,     Control::Range10, Control::Range20,
                               Control::Range40, Control::Range80, Control::Automatic, Control::Tile};

    for (const auto control : order)
    {
        ExpectSuccess(input.keyboard(instruments, {.key = Key::Tab}, Wide));
        EXPECT_EQ(instruments.focused(), control);
        EXPECT_EQ(instruments.settings(), saved);
    }

    ExpectSuccess(input.keyboard(instruments, BackTab, Wide));
    EXPECT_EQ(instruments.focused(), Control::Automatic);
    ExpectSuccess(input.keyboard(instruments, {.key = Key::Tab, .repeat = true}, Wide));
    EXPECT_EQ(instruments.focused(), Control::Automatic);
}

UNIT_TEST(PanelInput, EnterAndSpaceActivateTheFocusedButtonOnceOnRelease)
{
    for (const auto key : {Key::Enter, Key::NumpadEnter, Key::Space})
    {
        ExpectActivation(key);
    }
}

UNIT_TEST(PanelInput, TraversalSkipsCoveredButtonsAndChangingTheFrontRechecksFocusBeforeDrawing)
{
    constexpr fungl::Point overlap{.x = 772, .y = 104};
    panel::InstrumentPanel instruments;
    panel::PanelInput input;
    ExpectSuccess(input.mouse(instruments, Grab, Wide));
    ExpectSuccess(input.mouse(instruments, {.type = Mouse::Type::ButtonReleased, .position = overlap, .button = Mouse::Button::Left}, Wide));
    const auto saved = instruments.settings();

    // Reverse traversal normally starts at Auto, now under the radar.
    ExpectSuccess(input.keyboard(instruments, BackTab, Wide));
    EXPECT_EQ(instruments.focused(), Control::Range80);
    EXPECT_EQ(instruments.settings(), saved);
    ExpectSuccess(input.keyboard(instruments, {.key = Key::P}, Wide));
    EXPECT_EQ(instruments.focused(), Control::None);
    EXPECT_EQ(instruments.front(), Portal::Flight);
    ExpectSuccess(input.keyboard(instruments, BackTab, Wide));
    EXPECT_EQ(instruments.focused(), Control::Automatic);
}

UNIT_TEST(PanelInput, PortalShortcutKeepsVisibleFocusAndIgnoresModifiedTab)
{
    panel::InstrumentPanel instruments;
    panel::PanelInput input;
    ExpectSuccess(input.keyboard(instruments, {.key = Key::Tab}, Wide));
    ExpectSuccess(input.keyboard(instruments, {.key = Key::P}, Wide));
    EXPECT_EQ(instruments.front(), Portal::Radar);
    EXPECT_EQ(instruments.focused(), Control::Tile);
    ExpectSuccess(input.keyboard(instruments, {.key = Key::Tab, .modifiers = Keyboard::Modifiers::Control}, Wide));
    EXPECT_EQ(instruments.focused(), Control::Tile);
}

UNIT_TEST(PanelInput, ARangeKeyPressBelongsToOneKeyboardUntilRelease)
{
    panel::InstrumentPanel instruments;
    panel::PanelInput input;
    ExpectSuccess(input.keyboard(instruments, BackTab, Wide));
    ExpectSuccess(input.keyboard(instruments, BackTab, Wide));
    ExpectSuccess(input.keyboard(instruments, {.key = Key::Enter}, Wide));
    ExpectSuccess(input.keyboard(instruments, {.device = 1, .type = Keyboard::Type::Released, .key = Key::Enter}, Wide));
    ExpectSuccess(input.keyboard(instruments, {.key = Key::Tab}, Wide));
    EXPECT_EQ(instruments.range(), 40);
    EXPECT_EQ(instruments.focused(), Control::Range80);
    ExpectSuccess(input.keyboard(instruments, {.type = Keyboard::Type::Released, .key = Key::Enter}, Wide));
    EXPECT_EQ(instruments.range(), 80);
    EXPECT_EQ(instruments.front(), Portal::Radar);
}

UNIT_TEST(PanelInput, EscapeCancelsThePendingKeyAndRestoresTheSpaceShortcut)
{
    panel::InstrumentPanel instruments;
    panel::PanelInput input;
    ExpectSuccess(input.keyboard(instruments, BackTab, Wide));
    ExpectSuccess(input.keyboard(instruments, {.key = Key::Enter}, Wide));
    ExpectSuccess(input.keyboard(instruments, {.type = Keyboard::Type::Released, .key = Key::Space}, Wide));
    ASSERT_TRUE(instruments.state(Control::Automatic).pressed);
    ExpectSuccess(input.keyboard(instruments, {.key = Key::Escape}, Wide));
    EXPECT_EQ(instruments.focused(), Control::None);
    ExpectSuccess(input.keyboard(instruments, {.type = Keyboard::Type::Released, .key = Key::Enter}, Wide));
    EXPECT_TRUE(instruments.automatic());
    ExpectSuccess(input.keyboard(instruments, {.key = Key::Space}, Wide));
    EXPECT_TRUE(instruments.paused());
}

UNIT_TEST(PanelInput, MouseHoverLeavesKeyboardFocusAloneUntilPressed)
{
    panel::InstrumentPanel instruments;
    panel::PanelInput input;
    ExpectSuccess(input.keyboard(instruments, {.key = Key::Tab}, Wide));
    ExpectSuccess(input.mouse(instruments, {.type = Mouse::Type::Moved, .position = Pause}, Wide));
    EXPECT_TRUE(instruments.state(Control::Pause).hovered);
    EXPECT_TRUE(instruments.state(Control::Tile).focused);
    ExpectSuccess(input.mouse(instruments, {.type = Mouse::Type::Left}, Wide));
    EXPECT_FALSE(instruments.state(Control::Pause).hovered);
    EXPECT_EQ(instruments.focused(), Control::Tile);
    ExpectSuccess(input.mouse(instruments, PressPause, Wide));
    EXPECT_EQ(instruments.focused(), Control::None);
}

UNIT_TEST(PanelInput, MousePressCanLeaveAndReturnToTheOriginalButton)
{
    panel::InstrumentPanel instruments;
    panel::PanelInput input;
    ExpectSuccess(input.mouse(instruments, PressPause, Wide));
    ExpectSuccess(input.keyboard(instruments, {.key = Key::Space}, Wide));
    EXPECT_TRUE(instruments.state(Control::Pause).pressed);
    EXPECT_FALSE(instruments.paused());
    ExpectSuccess(input.mouse(instruments, {.type = Mouse::Type::Moved, .position = Reset}, Wide));
    EXPECT_FALSE(instruments.state(Control::Pause).pressed);
    EXPECT_FALSE(instruments.state(Control::Reset).pressed);
    ExpectSuccess(input.mouse(instruments, {.type = Mouse::Type::Moved, .position = Pause}, Wide));
    EXPECT_TRUE(instruments.state(Control::Pause).pressed);
    ExpectSuccess(input.mouse(instruments, ReleasePause, Wide));
    EXPECT_TRUE(instruments.paused());
}

UNIT_TEST(PanelInput, PointerMotionCannotCancelAKeyboardPress)
{
    panel::InstrumentPanel instruments;
    panel::PanelInput input;
    ExpectSuccess(input.keyboard(instruments, BackTab, Wide));
    ExpectSuccess(input.keyboard(instruments, {.key = Key::Enter}, Wide));
    ExpectSuccess(input.mouse(instruments, {.type = Mouse::Type::Moved, .position = Pause}, Wide));
    EXPECT_TRUE(instruments.state(Control::Pause).hovered);
    ExpectSuccess(input.mouse(instruments, {.type = Mouse::Type::Left}, Wide));
    EXPECT_FALSE(instruments.state(Control::Pause).hovered);
    EXPECT_TRUE(instruments.state(Control::Automatic).pressed);
    ExpectSuccess(input.keyboard(instruments, {.type = Keyboard::Type::Released, .key = Key::Enter}, Wide));
    EXPECT_FALSE(instruments.automatic());
}

UNIT_TEST(PanelInput, ReleasingOverADifferentButtonActivatesNeither)
{
    panel::InstrumentPanel instruments;
    panel::PanelInput input;
    // Either Resume or Reset would restart the paused simulation.
    ExpectSuccess(input.keyboard(instruments, {.key = Key::Space}, Wide));
    ASSERT_TRUE(instruments.paused());
    ExpectSuccess(input.mouse(instruments, PressPause, Wide));
    ExpectSuccess(input.mouse(instruments, {.type = Mouse::Type::ButtonReleased, .position = Reset, .button = Mouse::Button::Left}, Wide));
    EXPECT_TRUE(instruments.paused());
    EXPECT_FALSE(instruments.state(Control::Pause).pressed);
}

UNIT_TEST(PanelInput, OnlyTheInitiatingTouchCanActivateAButtonAndItLeavesNoHover)
{
    panel::InstrumentPanel instruments;
    panel::PanelInput input;
    constexpr Touch press{.type = Touch::Type::Pressed, .position = Pause};
    constexpr Touch release{.type = Touch::Type::Released, .position = Pause};
    ExpectSuccess(input.touch(instruments, press, Wide));
    ExpectSuccess(input.touch(instruments, {.type = Touch::Type::Released, .finger = 1, .position = Pause}, Wide));
    ExpectSuccess(input.touch(instruments, {.type = Touch::Type::Released, .position = Pause, .synthetic = true}, Wide));
    EXPECT_TRUE(instruments.state(Control::Pause).pressed);
    EXPECT_FALSE(instruments.paused());
    ExpectSuccess(input.touch(instruments, {.type = Touch::Type::Canceled, .position = Pause}, Wide));
    ExpectSuccess(input.touch(instruments, release, Wide));
    EXPECT_FALSE(instruments.paused());
    ExpectSuccess(input.touch(instruments, press, Wide));
    ExpectSuccess(input.touch(instruments, release, Wide));
    EXPECT_TRUE(instruments.paused());
    EXPECT_EQ(instruments.state(Control::Pause), panel::PanelButton::State{});
}

UNIT_TEST(PanelInput, LosingWindowFocusCancelsButtonFeedbackAndDiscardsLateReleases)
{
    panel::InstrumentPanel instruments;
    panel::PanelInput input;
    ExpectSuccess(input.keyboard(instruments, BackTab, Wide));
    ExpectSuccess(input.keyboard(instruments, {.key = Key::Enter}, Wide));
    input.window(instruments, Window::LostFocus);
    ExpectSuccess(input.keyboard(instruments, {.type = Keyboard::Type::Released, .key = Key::Enter}, Wide));
    EXPECT_EQ(instruments.state(Control::Automatic), panel::PanelButton::State{});
    EXPECT_TRUE(instruments.automatic());

    ExpectSuccess(input.mouse(instruments, {.type = Mouse::Type::Moved, .position = Pause}, Wide));
    ExpectSuccess(input.mouse(instruments, PressPause, Wide));
    input.window(instruments, Window::LostFocus);
    ExpectSuccess(input.mouse(instruments, ReleasePause, Wide));
    EXPECT_EQ(instruments.state(Control::Pause), panel::PanelButton::State{});
    EXPECT_FALSE(instruments.paused());
}
