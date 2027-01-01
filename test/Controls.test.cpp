#include "Test.h"

#include "../example/meteorcourier/Controls.h"

namespace
{
    using Key = fungl::EventKeyboard::Key;
    using Pad = fungl::EventGamepad;
    using Button = Pad::Button;
    using Axis = Pad::Axis;
    using enum Pad::Type;

    constexpr std::uint32_t First = 17;
    constexpr std::uint32_t Second = 42;

    struct Player
    {
        fungl::InputState input;
        Controls controls;

        auto key(Key key, fungl::EventKeyboard::Type type = fungl::EventKeyboard::Type::Pressed) -> void
        {
            input.handleEvent(fungl::EventKeyboard{.type = type, .key = key});
        }

        auto pad(Pad event) -> void
        {
            // The window updates its state before dispatching the event to the game.
            input.handleEvent(event);
            controls.handle(event, input);
        }

        auto loseFocus() -> void
        {
            input.handleEvent(fungl::EventWindow{.type = fungl::EventWindow::Type::LostFocus});
            controls.loseFocus();
        }

        auto gainFocus(const fungl::InputState& snapshot = {}) -> void
        {
            input.restoreHeld(snapshot);
            input.handleEvent(fungl::EventWindow{.type = fungl::EventWindow::Type::Focused});
            controls.gainFocus(input);
        }

        [[nodiscard]] auto read() const -> Actions
        {
            return controls.read(input);
        }
    };
}

UNIT_TEST(Controls, CommandsKeepQuickTapsAndIgnoreRepeats)
{
    Player player;
    player.key(Key::Space);
    player.key(Key::Space, fungl::EventKeyboard::Type::Released);
    player.key(Key::P);
    player.key(Key::M);
    player.key(Key::F);
    player.key(Key::L);
    player.key(Key::B);
    const auto actions = player.read();
    EXPECT_TRUE(actions.start);
    EXPECT_TRUE(actions.pause);
    EXPECT_TRUE(actions.musicVolume);
    EXPECT_TRUE(actions.effectsVolume);
    EXPECT_TRUE(actions.loadShip);
    EXPECT_TRUE(actions.chooseMusic);

    player.input.beginFrame();
    player.input.handleEvent(fungl::EventKeyboard{.key = Key::P, .repeat = true});
    const auto held = player.read();
    EXPECT_FALSE(held.start);
    EXPECT_FALSE(held.pause);
    EXPECT_FALSE(held.musicVolume);
    EXPECT_FALSE(held.effectsVolume);
    EXPECT_FALSE(held.loadShip);
    EXPECT_FALSE(held.chooseMusic);

    // An alternate pause binding can fire even while P remains held.
    player.key(Key::Escape);
    player.key(Key::Enter);
    EXPECT_TRUE(player.read().pause);
    EXPECT_TRUE(player.read().start);
}

UNIT_TEST(Controls, EquivalentDirectionsCombineAndDigitalOppositesOverrideTheStick)
{
    Player player;
    player.pad({.type = AxisMoved, .device = First, .axis = Axis::LeftX, .value = 1});
    player.key(Key::A);
    player.key(Key::Left);
    player.pad({.type = ButtonPressed, .device = First, .button = Button::DPadUp});
    constexpr float diagonal = std::numbers::sqrt2_v<float> / 2;
    const auto move = player.read().move;
    EXPECT_FLOAT_EQ(move.x, -diagonal);
    EXPECT_FLOAT_EQ(move.y, -diagonal);

    player.input.beginFrame();
    player.key(Key::A, fungl::EventKeyboard::Type::Released);
    player.pad({.type = ButtonReleased, .device = First, .button = Button::DPadUp});
    EXPECT_EQ(player.read().move, (fungl::Point{.x = -1}));
    player.pad({.type = ButtonPressed, .device = First, .button = Button::DPadRight});
    EXPECT_EQ(player.read().move, fungl::Point{});
    player.pad({.type = ButtonReleased, .device = First, .button = Button::DPadRight});
    player.key(Key::Left, fungl::EventKeyboard::Type::Released);
    EXPECT_EQ(player.read().move, (fungl::Point{.x = 1}));
}

UNIT_TEST(Controls, DriftUnboundInputsAndCommandsDoNotStealSteering)
{
    constexpr float deadZone = 0.2F;
    constexpr float tilt = 0.6F;
    constexpr float filtered = 0.5F;
    Player player;
    ASSERT_TRUE(player.input.setGamepadDeadZones({.leftStick = deadZone}));
    player.pad({.type = AxisMoved, .device = First, .axis = Axis::LeftY, .value = -tilt});
    player.pad({.type = AxisMoved, .device = Second, .axis = Axis::LeftX, .value = deadZone});
    player.pad({.type = AxisMoved, .device = Second, .axis = Axis::RightX, .value = 1});
    player.pad({.type = ButtonPressed, .device = Second, .button = Button::East});
    player.pad({.type = ButtonPressed, .device = Second, .button = Button::South});
    player.pad({.type = ButtonReleased, .device = Second, .button = Button::South});
    EXPECT_FLOAT_EQ(player.read().move.y, -filtered);
    EXPECT_TRUE(player.read().start);

    player.pad({.type = ButtonPressed, .device = First, .button = Button::Start});
    player.pad({.type = ButtonPressed, .device = First, .button = Button::LeftShoulder});
    player.pad({.type = ButtonPressed, .device = Second, .button = Button::RightShoulder});
    player.pad({.type = ButtonPressed, .device = Second, .button = Button::DPadDown});
    const auto actions = player.read();
    EXPECT_EQ(actions.move, (fungl::Point{.y = 1}));
    EXPECT_TRUE(actions.start);
    EXPECT_TRUE(actions.pause);
    EXPECT_TRUE(actions.musicVolume);
    EXPECT_TRUE(actions.effectsVolume);
    player.input.beginFrame();
    EXPECT_FALSE(player.read().start);
    EXPECT_FALSE(player.read().pause);
}

UNIT_TEST(Controls, OnlyDamageRumblesTheSteeringPad)
{
    Player player;
    constexpr FlightEvents hit{.hit = true};
    player.key(Key::A);
    player.pad({.type = ButtonPressed, .device = First, .button = Button::South});
    EXPECT_FALSE(player.controls.rumbleTarget(hit));
    player.key(Key::A, fungl::EventKeyboard::Type::Released);

    player.pad({.type = AxisMoved, .device = First, .axis = Axis::LeftY, .value = 1});
    player.pad({.type = ButtonPressed, .device = Second, .button = Button::Start});
    player.pad({.type = ButtonPressed, .device = Second, .button = Button::RightShoulder});
    const auto actions = player.read();
    EXPECT_TRUE(actions.pause);
    EXPECT_TRUE(actions.effectsVolume);
    EXPECT_EQ(actions.move, (fungl::Point{.y = 1}));
    EXPECT_FALSE(player.controls.rumbleTarget({}));
    EXPECT_FALSE(player.controls.rumbleTarget({.pickups = 1}));
    EXPECT_EQ(player.controls.rumbleTarget(hit), First);

    player.pad({.type = ButtonPressed, .device = Second, .button = Button::DPadDown});
    player.pad({.type = Disconnected, .device = First});
    EXPECT_EQ(player.controls.rumbleTarget(hit), Second);
    player.pad({.type = Remapped, .device = Second});
    EXPECT_FALSE(player.controls.rumbleTarget(hit));
    player.pad({.type = AxisMoved, .device = Second, .axis = Axis::LeftX, .value = 1});
    EXPECT_EQ(player.controls.rumbleTarget(hit), Second);
    player.pad({.type = Disconnected, .device = Second});
    EXPECT_FALSE(player.controls.rumbleTarget(hit));
    EXPECT_EQ(player.read().move, fungl::Point{});
    player.key(Key::A);
    EXPECT_EQ(player.read().move, (fungl::Point{.x = -1}));
}

UNIT_TEST(Controls, DisconnectAndRemapClearOnlyTheAffectedPad)
{
    for (const auto change : {Disconnected, Remapped})
    {
        Player player;
        player.key(Key::Space);
        player.pad({.type = ButtonPressed, .device = First, .button = Button::Start});
        player.pad({.type = ButtonPressed, .device = First, .button = Button::DPadLeft});
        player.pad({.type = Connected, .device = Second});
        player.pad({.type = change, .device = Second});
        EXPECT_EQ(player.read().move, (fungl::Point{.x = -1}));
        player.pad({.type = change, .device = First});
        EXPECT_EQ(player.read().move, fungl::Point{});
        EXPECT_FALSE(player.read().pause);
        EXPECT_TRUE(player.read().start);
    }
}

UNIT_TEST(Controls, ReassignedAxesKeepPartialTravelAndLimitDiagonalSpeed)
{
    Player player;
    auto bindings = player.controls.getBindings();
    bindings.vertical = Axis::RightY;
    player.controls.setBindings(std::move(bindings));
    constexpr float half = 0.5F;
    player.pad({.type = AxisMoved, .device = First, .axis = Axis::LeftX, .value = half});
    player.pad({.type = AxisMoved, .device = First, .axis = Axis::RightY, .value = -half});
    EXPECT_EQ(player.read().move, (fungl::Point{.x = half, .y = -half}));

    player.pad({.type = AxisMoved, .device = First, .axis = Axis::LeftX, .value = 1});
    player.pad({.type = AxisMoved, .device = First, .axis = Axis::RightY, .value = -1});
    const auto move = player.read().move;
    constexpr float diagonal = std::numbers::sqrt2_v<float> / 2;
    EXPECT_FLOAT_EQ(move.x, diagonal);
    EXPECT_FLOAT_EQ(move.y, -diagonal);
}

UNIT_TEST(Controls, ReplacementBindingsSurviveFocusLossWithoutStaleActions)
{
    Player player;
    auto bindings = player.controls.getBindings();
    bindings.start = {.keys = {Key::Z}, .buttons = {Button::North, Button::East}};
    bindings.up = {.keys = {Key::I}, .buttons = {Button::West}};
    bindings.horizontal = Axis::RightX;
    bindings.vertical = Axis::RightY;
    player.controls.setBindings(std::move(bindings));
    player.key(Key::Space);
    player.key(Key::W);
    player.pad({.type = ButtonPressed, .device = First, .button = Button::South});
    player.pad({.type = AxisMoved, .device = First, .axis = Axis::LeftX, .value = 1});
    EXPECT_FALSE(player.read().start);
    EXPECT_EQ(player.read().move, fungl::Point{});

    player.key(Key::Z);
    player.pad({.type = ButtonPressed, .device = First, .button = Button::West});
    EXPECT_TRUE(player.read().start);
    EXPECT_EQ(player.read().move, (fungl::Point{.y = -1}));
    player.loseFocus();
    player.gainFocus();
    EXPECT_FALSE(player.read().start);
    EXPECT_EQ(player.read().move, fungl::Point{});
    EXPECT_FALSE(player.controls.rumbleTarget({.hit = true}));

    player.pad({.type = ButtonPressed, .device = Second, .button = Button::East});
    player.pad({.type = AxisMoved, .device = Second, .axis = Axis::RightY, .value = 1});
    EXPECT_TRUE(player.read().start);
    EXPECT_EQ(player.read().move, (fungl::Point{.y = 1}));
}

UNIT_TEST(Controls, FocusRestoresBoundSteeringWithoutFiringCommands)
{
    Player player;
    auto bindings = player.controls.getBindings();
    bindings.right.buttons = {Button::East};
    player.controls.setBindings(std::move(bindings));
    player.pad({.type = Connected, .device = First});
    player.loseFocus();
    player.key(Key::Space);
    EXPECT_FALSE(player.read().start);
    EXPECT_EQ(player.read().move, fungl::Point{});

    fungl::InputState held;
    held.handleEvent(fungl::EventKeyboard{.key = Key::W});
    held.handleEvent(fungl::EventKeyboard{.key = Key::Space});
    held.handleEvent(fungl::EventKeyboard{.key = Key::P});
    held.handleEvent(fungl::EventKeyboard{.key = Key::L});
    held.handleEvent(fungl::EventKeyboard{.key = Key::B});
    held.handleEvent(Pad{.type = ButtonPressed, .device = First, .button = Button::East});
    held.handleEvent(Pad{.type = ButtonPressed, .device = First, .button = Button::South});
    held.handleEvent(Pad{.type = ButtonPressed, .device = First, .button = Button::Start});
    held.handleEvent(Pad{.type = ButtonPressed, .device = First, .button = Button::LeftShoulder});
    held.handleEvent(Pad{.type = ButtonPressed, .device = First, .button = Button::RightShoulder});
    player.gainFocus(held);
    const auto restored = player.read();
    constexpr float diagonal = std::numbers::sqrt2_v<float> / 2;
    EXPECT_FLOAT_EQ(restored.move.x, diagonal);
    EXPECT_FLOAT_EQ(restored.move.y, -diagonal);
    EXPECT_FALSE(restored.start);
    EXPECT_FALSE(restored.pause);
    EXPECT_FALSE(restored.musicVolume);
    EXPECT_FALSE(restored.effectsVolume);
    EXPECT_FALSE(restored.loadShip);
    EXPECT_FALSE(restored.chooseMusic);
    player.key(Key::Space, fungl::EventKeyboard::Type::Released);
    player.key(Key::Space);
    player.pad({.type = ButtonReleased, .device = First, .button = Button::Start});
    player.pad({.type = ButtonPressed, .device = First, .button = Button::Start});
    EXPECT_TRUE(player.read().start);
    EXPECT_TRUE(player.read().pause);
}

UNIT_TEST(Controls, FocusPrefersTheLastSteeringPadOnlyWhileItStillSteers)
{
    Player player;
    constexpr FlightEvents hit{.hit = true};
    constexpr float deadZone = 0.2F;
    constexpr float tilt = 0.6F;
    constexpr float filtered = 0.5F;
    ASSERT_TRUE(player.input.setGamepadDeadZones({.leftStick = deadZone}));
    player.pad({.type = Connected, .device = First});
    player.pad({.type = ButtonPressed, .device = Second, .button = Button::DPadDown});
    player.loseFocus();
    EXPECT_FALSE(player.controls.rumbleTarget(hit));
    fungl::InputState held;
    held.handleEvent(Pad{.type = ButtonPressed, .device = First, .button = Button::DPadLeft});
    held.handleEvent(Pad{.type = AxisMoved, .device = Second, .axis = Axis::LeftX, .value = tilt});
    player.gainFocus(held);
    EXPECT_EQ(player.controls.rumbleTarget(hit), Second);
    EXPECT_FLOAT_EQ(player.read().move.x, filtered);

    player.loseFocus();
    held.handleEvent(Pad{.type = AxisMoved, .device = Second, .axis = Axis::LeftX, .value = deadZone});
    held.handleEvent(Pad{.type = AxisMoved, .device = Second, .axis = Axis::RightX, .value = 1});
    held.handleEvent(Pad{.type = ButtonPressed, .device = Second, .button = Button::South});
    player.gainFocus(held);
    EXPECT_EQ(player.controls.rumbleTarget(hit), First);
    EXPECT_EQ(player.read().move, (fungl::Point{.x = -1}));
    EXPECT_FALSE(player.read().start);
}

UNIT_TEST(Controls, OnlyAcceptsTheFirstPngOfACompletedDrop)
{
    using enum fungl::EventDrop::Type;
    Controls controls;
    controls.drop({.type = Began, .path = {}, .text = {}});
    controls.drop({.type = Text, .path = {}, .text = "from-text.png"});
    controls.drop({.type = File, .path = "unrelated.jpg", .text = {}});
    controls.drop({.type = File, .path = u8"\u8239.PnG", .text = {}});
    controls.drop({.type = File, .path = "extra.png", .text = {}});
    EXPECT_FALSE(controls.takeShip());
    controls.drop({.type = Completed, .path = {}, .text = {}});
    EXPECT_EQ(controls.takeShip(), std::filesystem::path{u8"\u8239.PnG"});
    EXPECT_FALSE(controls.takeShip());
    controls.drop({.type = Began, .path = {}, .text = {}});
    controls.drop({.type = File, .path = "discard.png", .text = {}});
    controls.drop({.type = Cancelled, .path = {}, .text = {}});
    controls.drop({.type = Completed, .path = {}, .text = {}});
    EXPECT_FALSE(controls.takeShip());
}
