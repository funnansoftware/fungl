#include "Test.h"

#include "../example/instrumentpanel/PanelInput.h"

namespace
{
    using Keyboard = fungl::EventKeyboard;
    using Key = Keyboard::Key;
    using Mouse = fungl::EventMouse;
    using Touch = fungl::EventTouch;
    using Window = fungl::EventWindow::Type;
    using panel::Portal;

    constexpr fungl::Size Wide{.width = 1184, .height = 680};
    constexpr fungl::Point Title{.x = 100, .y = 104};
    constexpr fungl::Point Drop{.x = 440, .y = 115};
    constexpr fungl::Point Flight{.x = 882, .y = 368};
    constexpr fungl::Point Radar{.x = 302, .y = 368};
    constexpr Mouse Grab{.type = Mouse::Type::ButtonPressed, .position = Title, .button = Mouse::Button::Left};

    auto ExpectSuccess(const std::expected<void, fungl::Error>& result) -> void
    {
        EXPECT_TRUE(result) << result.error().message;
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
    input.keyboard(instruments, {.key = Key::Tab});
    EXPECT_EQ(instruments.focus(), Portal::Radar);
    EXPECT_EQ(instruments.layout(Wide).bounds(Portal::Radar), initial);
    EXPECT_TRUE(instruments.automatic());
    EXPECT_EQ(instruments.range(), 40);
    ExpectSuccess(input.touch(instruments, {.type = Touch::Type::Released, .position = Drop}, Wide));
    EXPECT_NE(instruments.layout(Wide).bounds(Portal::Radar), initial);
    input.keyboard(instruments, {.key = Key::Tab});
    EXPECT_EQ(instruments.focus(), Portal::Flight);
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
    input.keyboard(instruments, {.key = Key::Escape});
    EXPECT_EQ(instruments.layout(Wide).bounds(Portal::Radar), initial);
    ExpectSuccess(
        input.mouse(instruments, {.type = Mouse::Type::ButtonPressed, .position = Flight, .button = Mouse::Button::Left, .synthetic = true}, Wide));
    ExpectSuccess(input.touch(instruments, {.type = Touch::Type::Pressed, .position = Flight, .synthetic = true}, Wide));
    EXPECT_TRUE(instruments.automatic());
    ExpectSuccess(input.touch(instruments, {.type = Touch::Type::Pressed, .position = Flight}, Wide));
    EXPECT_FALSE(instruments.automatic());
}
