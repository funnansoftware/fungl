#include "Test.h"

import std;
import fungl;
import fungl.scene;
import fungl.ui;

namespace
{
    namespace ui = fungl::ui;
    using Keyboard = fungl::EventKeyboard;
    using Key = Keyboard::Key;
    using Mod = Keyboard::Modifiers;
    using Mouse = fungl::EventMouse;
    using Touch = fungl::EventTouch;
    using Window = fungl::EventWindow;
    constexpr fungl::Size Size{.width = 300, .height = 200};
    constexpr fungl::Bounds First{.left = 10, .top = 10, .right = 90, .bottom = 40};
    constexpr fungl::Bounds Second{.left = 110, .top = 10, .right = 190, .bottom = 40};
    constexpr fungl::Bounds Third{.left = 210, .top = 10, .right = 290, .bottom = 40};
    constexpr fungl::Point Inside{.x = 20, .y = 20};
    constexpr fungl::Point Outside{.x = 130, .y = 30};
    constexpr Mouse Press{.type = Mouse::Type::ButtonPressed, .position = Inside, .button = Mouse::Button::Left};
    constexpr Mouse Release{.type = Mouse::Type::ButtonReleased, .position = Inside, .button = Mouse::Button::Left};

    struct ControlsInput : testing::Test
    {
        fungl::scene::Scene scene;
        ui::Controls controls{scene};
        const ui::View view{.size = Size, .mapping = fungl::ViewMapping{Size}};

        [[nodiscard]] auto send(const fungl::Event& event) -> ui::Reply
        {
            auto reply = controls.route(event, view);

            if (!reply)
            {
                ADD_FAILURE() << reply.error().message;
                return {};
            }

            return *reply;
        }

        [[nodiscard]] auto key(Key code, Mod modifiers = Mod::None) -> ui::Reply
        {
            const auto down = send(Keyboard{.key = code, .modifiers = modifiers});
            const auto up = send(Keyboard{.type = Keyboard::Type::Released, .key = code, .modifiers = modifiers});
            EXPECT_EQ(up.handled, down.handled);
            EXPECT_FALSE(up.action);
            return down;
        }

        auto tab(ui::Target target, Mod modifiers = Mod::None) -> void
        {
            const auto reply = key(Key::Tab, modifiers);
            EXPECT_TRUE(reply.handled);
            EXPECT_FALSE(reply.action);
            EXPECT_EQ(reply.tabExit, ui::TabExit::None);
            EXPECT_EQ(controls.interaction().focused, target);
        }

        auto exitTab(ui::TabExit direction) -> void
        {
            const auto reply = key(Key::Tab, direction == ui::TabExit::Backward ? Mod::Shift : Mod::None);
            EXPECT_FALSE(reply.handled);
            EXPECT_EQ(reply.tabExit, direction);
            EXPECT_FALSE(reply.hit || reply.controlHit || reply.action || controls.interaction().focused);
        }

        auto choose(ui::ControlId id, Key code, std::size_t selected) -> void
        {
            const auto reply = key(code);
            EXPECT_TRUE(reply.handled);
            EXPECT_EQ(reply.chosen(id), selected);
            EXPECT_EQ(controls.interaction().focused, (ui::Target{id, selected}));
        }
    };
}

UNIT_TEST_F(ControlsInput, OnlyTheCapturedMouseAndButtonCanReleaseAndTheLastPositionCounts)
{
    const auto save = controls.add(controls.root(), ui::Button{.text = "Save"});
    ASSERT_TRUE(save);
    ASSERT_TRUE(controls.arrange(*save, First));
    const auto hover = send(Mouse{.position = Inside});
    EXPECT_FALSE(hover.handled);
    EXPECT_TRUE(hover.controlHit && hover.controlHit->target == ui::Target{*save});
    const auto wheel = send(Mouse{.type = Mouse::Type::WheelScrolled, .position = Inside});
    EXPECT_FALSE(wheel.handled);
    EXPECT_TRUE(wheel.controlHit && !wheel.hit);
    ASSERT_TRUE(send(Press).handled);
    EXPECT_TRUE(controls.interaction().armed);
    EXPECT_TRUE(send(Mouse{.type = Mouse::Type::WheelScrolled}).handled);
    EXPECT_TRUE(key(Key::Tab).handled);

    const auto moved = send(Mouse{.position = Outside});
    EXPECT_TRUE(moved.handled);
    EXPECT_TRUE(moved.controlHit && moved.controlHit->local == (fungl::Point{120, 20}));
    EXPECT_FALSE(controls.interaction().armed);
    EXPECT_TRUE(send(Mouse{.position = Inside}).handled);
    EXPECT_TRUE(controls.interaction().armed);
    EXPECT_FALSE(send(Mouse{.type = Mouse::Type::Left}).handled);
    EXPECT_FALSE(controls.interaction().hovered);
    EXPECT_FALSE(controls.interaction().armed);

    auto other = Release;
    other.device = 1;
    EXPECT_FALSE(send(other).action);
    other.device = Release.device;
    other.button = Mouse::Button::Right;
    EXPECT_FALSE(send(other).action);
    EXPECT_EQ(controls.interaction().pressed, ui::Target{*save});

    const auto reply = send(Release);
    EXPECT_TRUE(reply.handled);
    EXPECT_EQ(reply.activated(), *save);
    EXPECT_TRUE(reply.activated(*save));
    EXPECT_FALSE(reply.activated(controls.root()));
    EXPECT_FALSE(reply.toggled(*save) || reply.chosen(*save));
    EXPECT_FALSE(send(Release).action);
    ASSERT_TRUE(send(Press).handled);
    const auto canceled = send(Mouse{.type = Mouse::Type::ButtonReleased, .position = Outside, .button = Mouse::Button::Left});
    EXPECT_TRUE(canceled.handled);
    EXPECT_FALSE(canceled.action);
}

UNIT_TEST_F(ControlsInput, StationaryHoverFollowsPlacementStackingAndViewWithoutNewMotion)
{
    const auto back = scene.addGroup(scene.root());
    const auto front = scene.addGroup(scene.root());
    ASSERT_TRUE(back && front);
    const auto first = controls.add(*back, ui::Button{.text = "First"});
    const auto second = controls.add(*front, ui::Button{.text = "Second"});
    ASSERT_TRUE(first && second);
    ASSERT_TRUE(controls.arrange(*first, First));
    ASSERT_TRUE(controls.arrange(*second, First));
    ASSERT_TRUE(send(Mouse{.position = Inside}).controlHit);
    const auto check = [&](ui::ControlId expected)
    {
        ASSERT_TRUE(controls.layout(view));
        EXPECT_EQ(controls.interaction().hovered, ui::Target{expected});
    };

    check(*second);
    ASSERT_TRUE(scene.moveBefore(*front, *back));
    check(*first);
    ASSERT_TRUE(scene.setVisible(*back, false));
    check(*second);
    ASSERT_TRUE(scene.setVisible(*back, true));
    check(*first);
    constexpr auto shift = Second.left - First.left;
    const std::array edits{fungl::scene::TransformEdit{.id = *back, .local = {.tx = shift}}};
    ASSERT_TRUE(scene.setTransforms(edits));
    check(*second);
    ASSERT_TRUE(scene.setTransform(*back, {}));
    check(*first);
    ASSERT_TRUE(scene.setViewport(*back, fungl::Viewport{.position = {.x = shift}, .size = Size}));
    check(*second);
    ASSERT_TRUE(scene.setViewport(*back, std::nullopt));
    check(*first);
    ASSERT_TRUE(scene.setCamera(*back, fungl::Camera{.position = fungl::Point{.x = 500}}));
    check(*second);

    auto shifted = view;
    shifted.mapping = view.mapping.nested({.transform = {.tx = shift}});
    ASSERT_TRUE(controls.layout(shifted));
    EXPECT_FALSE(controls.interaction().hovered);
    check(*second);
    ASSERT_TRUE(scene.remove(*front));
    ASSERT_TRUE(controls.layout(view));
    EXPECT_FALSE(controls.interaction().hovered);
    EXPECT_FALSE(controls.contains(*second));
}

UNIT_TEST_F(ControlsInput, StationaryHoverRechecksApplicationPolicyAndReplacementGeometry)
{
    const auto save = controls.add(controls.root(), ui::Button{.text = "Save"});
    ASSERT_TRUE(save);
    ASSERT_TRUE(controls.arrange(*save, First));
    constexpr fungl::Rectangle cover{.size = Size};
    const auto leaf = scene.add(scene.root(), cover);
    ASSERT_TRUE(leaf);
    ASSERT_TRUE(send(Mouse{.position = Inside}).controlHit);
    bool solid = true;
    int calls{};
    ASSERT_TRUE(controls.setHitTest(
        [&](auto id, auto)
        {
            EXPECT_EQ(id, *leaf);
            ++calls;
            return solid;
        }));
    ASSERT_TRUE(controls.layout(view));
    EXPECT_FALSE(controls.interaction().hovered);
    solid = false;
    ASSERT_TRUE(controls.layout(view));
    EXPECT_EQ(controls.interaction().hovered, ui::Target{*save});
    solid = true;
    ASSERT_TRUE(controls.layout(view));
    EXPECT_FALSE(controls.interaction().hovered);
    EXPECT_EQ(calls, 3);

    ASSERT_TRUE(scene.update(*leaf, fungl::Rectangle{}));
    ASSERT_TRUE(controls.layout(view));
    EXPECT_EQ(controls.interaction().hovered, ui::Target{*save});
    ASSERT_TRUE(scene.update(*leaf, cover));
    ASSERT_TRUE(controls.layout(view));
    EXPECT_FALSE(controls.interaction().hovered);
    EXPECT_EQ(calls, 4);
    ASSERT_TRUE(controls.setHitTest({}));
    ASSERT_TRUE(controls.layout(view));
    EXPECT_EQ(controls.interaction().hovered, ui::Target{*save});
}

UNIT_TEST_F(ControlsInput, NonActivatingSequencesKeepTheirOwnerAcrossTargets)
{
    const auto button = controls.add(controls.root(), ui::Button{.text = "Save"});
    ASSERT_TRUE(button);
    ASSERT_TRUE(controls.arrange(*button, First));
    const auto right = Mouse::Button::Right;
    EXPECT_TRUE(send(Mouse{.type = Mouse::Type::ButtonPressed, .position = Inside, .button = right}).handled);
    EXPECT_FALSE(controls.interaction().pressed);
    EXPECT_TRUE(send(Mouse{.type = Mouse::Type::ButtonReleased, .position = Outside, .button = right}).handled);
    EXPECT_FALSE(send(Mouse{.type = Mouse::Type::ButtonPressed, .position = Outside, .button = right}).handled);
    EXPECT_FALSE(send(Mouse{.type = Mouse::Type::ButtonReleased, .position = Inside, .button = right}).handled);

    ASSERT_TRUE(controls.setEnabled(*button, false));
    const auto disabled = send(Touch{.position = Inside});
    EXPECT_TRUE(disabled.handled && disabled.controlHit && !disabled.controlHit->enabled);
    EXPECT_FALSE(controls.interaction().pressed);
    ASSERT_TRUE(controls.setEnabled(*button, true));
    EXPECT_TRUE(send(Touch{.type = Touch::Type::Moved, .position = Outside}).handled);
    const auto end = send(Touch{.type = Touch::Type::Released, .position = Inside});
    EXPECT_TRUE(end.handled);
    EXPECT_FALSE(end.action);
    EXPECT_FALSE(controls.interaction().hovered);
    EXPECT_FALSE(send(Touch{.position = Outside}).handled);
    EXPECT_FALSE(send(Touch{.type = Touch::Type::Moved, .position = Inside}).handled);
    EXPECT_FALSE(send(Touch{.type = Touch::Type::Released, .position = Inside}).handled);
}

UNIT_TEST_F(ControlsInput, SyntheticAndCompetingPointersCannotStealATouchOrActivateTwice)
{
    const auto tile = controls.add(controls.root(), ui::Toggle{.text = "Tile"});
    ASSERT_TRUE(tile);
    ASSERT_TRUE(controls.arrange(*tile, First));
    auto synthetic = Press;
    synthetic.synthetic = true;
    EXPECT_TRUE(send(synthetic).handled);
    EXPECT_FALSE(controls.interaction().pressed);
    ASSERT_TRUE(send(Touch{.position = Inside}).handled);
    const auto competitor = send(Touch{.finger = 1, .position = Inside});
    EXPECT_TRUE(competitor.handled);
    EXPECT_FALSE(competitor.controlHit);
    EXPECT_TRUE(send(Touch{.type = Touch::Type::Moved, .finger = 1, .position = Outside}).handled);
    EXPECT_TRUE(controls.interaction().armed);
    EXPECT_TRUE(send(Touch{.type = Touch::Type::Released, .position = Inside, .synthetic = true}).handled);
    EXPECT_FALSE(send(Touch{.type = Touch::Type::Released, .device = 2, .position = Inside}).action);
    const auto first = send(Touch{.type = Touch::Type::Released, .position = Inside});
    EXPECT_EQ(first.toggled(*tile), true);
    EXPECT_FALSE(controls.interaction().hovered);
    const auto late = send(Touch{.type = Touch::Type::Released, .finger = 1, .position = Inside});
    EXPECT_TRUE(late.handled);
    EXPECT_FALSE(late.action);

    EXPECT_TRUE(send(Touch{.position = Inside}).handled);
    EXPECT_TRUE(send(Touch{.type = Touch::Type::Canceled, .position = Inside}).handled);
    EXPECT_FALSE(send(Touch{.type = Touch::Type::Released, .position = Inside}).action);
    EXPECT_TRUE(send(Press).handled);
    const auto second = send(Release);
    EXPECT_EQ(second.toggled(*tile), false);
    EXPECT_EQ(second.toggled(*tile), false);
}

UNIT_TEST_F(ControlsInput, ArmedKeyRejectsCompetingPressButFollowsModifierChangesOnRelease)
{
    const auto save = controls.add(controls.root(), ui::Button{.text = "Save"});
    const auto undo = controls.add(controls.root(), ui::Button{.text = "Undo"});
    ASSERT_TRUE(save && undo);
    ASSERT_TRUE(controls.arrange(*save, First));
    ASSERT_TRUE(controls.arrange(*undo, Second));
    EXPECT_FALSE(key(Key::Space).handled);
    tab(*save);
    EXPECT_FALSE(key(Key::Enter, Mod::Alt).handled);
    EXPECT_TRUE(send(Keyboard{.key = Key::Space}).handled);
    const auto repeated = send(Keyboard{.key = Key::Space, .repeat = true});
    EXPECT_TRUE(repeated.handled);
    EXPECT_FALSE(repeated.action);
    EXPECT_FALSE(send(Mouse{.position = Outside}).handled);
    EXPECT_EQ(controls.interaction().hovered, ui::Target{*undo});
    const auto competing = send(Mouse{.type = Mouse::Type::ButtonPressed, .position = Outside, .button = Mouse::Button::Left});
    EXPECT_TRUE(competing.handled);
    EXPECT_FALSE(competing.controlHit);
    EXPECT_EQ(controls.interaction().focused, ui::Target{*save});
    EXPECT_FALSE(send(Keyboard{.device = 2, .type = Keyboard::Type::Released, .key = Key::Space}).action);
    EXPECT_FALSE(send(Keyboard{.type = Keyboard::Type::Released, .key = Key::Enter}).action);
    EXPECT_TRUE(controls.interaction().armed);

    const auto released = send(Keyboard{.type = Keyboard::Type::Released, .key = Key::Space, .modifiers = Mod::Control});
    EXPECT_TRUE(released.activated(*save));
    const auto late = send(Release);
    EXPECT_TRUE(late.handled);
    EXPECT_FALSE(late.action);
    tab(*undo);
}

UNIT_TEST_F(ControlsInput, CanceledPressKeepsOwnershipThroughItsLateRelease)
{
    const auto toolbar = controls.add(controls.root(), ui::Group{});
    ASSERT_TRUE(toolbar);
    const auto save = controls.add(*toolbar, ui::Button{.text = "Save"});
    ASSERT_TRUE(save);
    ASSERT_TRUE(controls.arrange(*save, First));

    for (const auto hide : {false, true})
    {
        ASSERT_TRUE(send(Press).handled);
        ASSERT_TRUE(hide ? controls.setVisible(*toolbar, false) : controls.setEnabled(*toolbar, false));
        ASSERT_TRUE(hide ? controls.setVisible(*toolbar, true) : controls.setEnabled(*toolbar, true));
        EXPECT_FALSE(controls.interaction().pressed);
        const auto release = send(Release);
        EXPECT_TRUE(release.handled);
        EXPECT_FALSE(release.action);
    }

    tab(*save);
    EXPECT_TRUE(send(Keyboard{.key = Key::NumpadEnter}).handled);
    EXPECT_TRUE(key(Key::Escape).handled);
    EXPECT_FALSE(controls.interaction().focused);
    const auto late = send(Keyboard{.type = Keyboard::Type::Released, .key = Key::NumpadEnter});
    EXPECT_TRUE(late.handled);
    EXPECT_FALSE(late.action);
    EXPECT_FALSE(key(Key::Escape).handled);
}

UNIT_TEST_F(ControlsInput, WindowEventsBypassInvalidPlacementAndCancelRestorationOnNewInput)
{
    const auto button = controls.add(controls.root(), ui::Button{.text = "Save"});
    ASSERT_TRUE(button);
    ASSERT_TRUE(controls.arrange(*button, First));
    tab(*button);
    ASSERT_TRUE(send(Keyboard{.key = Key::Enter}).handled);
    auto invalid = view;
    invalid.pixelDensity = 0;
    ASSERT_FALSE(controls.layout(invalid));
    const auto lost = controls.route(Window{Window::Type::LostFocus}, invalid);
    ASSERT_TRUE(lost);
    EXPECT_FALSE(lost->handled || lost->action || lost->hit || lost->controlHit);
    EXPECT_FALSE(controls.interaction().focused);
    EXPECT_FALSE(send(Keyboard{.type = Keyboard::Type::Released, .key = Key::Enter}).action);
    EXPECT_FALSE(send(Window{Window::Type::Focused}).handled);
    controls.cancel();
    ASSERT_TRUE(controls.layout(view));
    EXPECT_FALSE(controls.interaction().focused);
    const auto closed = controls.route(Window{Window::Type::Closed}, invalid);
    ASSERT_TRUE(closed);
    EXPECT_FALSE(closed->handled);
}

UNIT_TEST_F(ControlsInput, RestoresOnlyExposedFocusAndKeepsTheTabPositionAfterAnOverlayAppears)
{
    const auto save = controls.add(controls.root(), ui::Button{.text = "Save"});
    const auto undo = controls.add(controls.root(), ui::Button{.text = "Undo"});
    const auto redo = controls.add(controls.root(), ui::Button{.text = "Redo"});
    ASSERT_TRUE(save && undo && redo);
    ASSERT_TRUE(controls.arrange(*save, First));
    ASSERT_TRUE(controls.arrange(*undo, Second));
    ASSERT_TRUE(controls.arrange(*redo, Third));
    controls.setTabPolicy(ui::TabPolicy::Leave);
    tab(*save);
    tab(*undo);
    ASSERT_TRUE(send(Keyboard{.key = Key::Enter}).handled);
    EXPECT_FALSE(send(Window{Window::Type::LostFocus}).handled);
    EXPECT_FALSE(send(Window{Window::Type::Focused}).handled);
    const auto restored = controls.accessibility(view);
    ASSERT_TRUE(restored);
    ASSERT_EQ(std::size(*restored), 3UZ);
    EXPECT_TRUE((*restored)[1].state.test(ui::AccessibleState::Focused));
    EXPECT_FALSE(controls.interaction().pressed);
    const auto release = send(Keyboard{.type = Keyboard::Type::Released, .key = Key::Enter});
    EXPECT_FALSE(release.handled || release.action);

    EXPECT_FALSE(send(Window{Window::Type::LostFocus}).handled);
    const auto overlay = controls.add(controls.root(), ui::Panel{});
    ASSERT_TRUE(overlay);
    ASSERT_TRUE(controls.arrange(*overlay, Second));
    EXPECT_FALSE(send(Window{Window::Type::Focused}).handled);
    const auto covered = controls.accessibility(view);
    ASSERT_TRUE(covered);
    ASSERT_EQ(std::size(*covered), 2UZ);
    EXPECT_FALSE(controls.interaction().focused);
    tab(*redo);
    exitTab(ui::TabExit::Forward);
    ASSERT_TRUE(controls.remove(*overlay));
    tab(*save);
}

UNIT_TEST_F(ControlsInput, MovingAndNestingGuardsReleasesRoutingOnlyAfterTheLastOwner)
{
    const auto button = controls.add(controls.root(), ui::Button{.text = "Save"});
    ASSERT_TRUE(button);
    ASSERT_TRUE(controls.arrange(*button, First));
    ASSERT_TRUE(send(Press).handled);
    std::optional<ui::InputSuspension> outer;

    {
        auto first = controls.suspend();
        outer.emplace(std::move(first));
        const auto second = controls.suspend();
        EXPECT_FALSE(controls.interaction().pressed || controls.interaction().hovered);
        const auto report = controls.sync(view);
        EXPECT_TRUE(report && std::empty(report->failures));
        const auto snapshot = controls.accessibility(view);
        EXPECT_TRUE(snapshot && std::size(*snapshot) == 1);
    }

    auto invalid = view;
    invalid.scale = 0;
    const auto tabPress = controls.route(Keyboard{.key = Key::Tab}, invalid);
    EXPECT_TRUE(tabPress && !tabPress->handled && tabPress->tabExit == ui::TabExit::None);
    EXPECT_EQ(controls.focus(*button, invalid), false);
    const auto activation = controls.activate(*button, invalid);
    EXPECT_TRUE(activation && !activation->handled);
    const auto mouse = send(Press);
    EXPECT_FALSE(mouse.handled || mouse.hit || mouse.controlHit);
    outer.reset();
    EXPECT_FALSE(send(Release).action);
    EXPECT_TRUE(send(Press).handled);
    EXPECT_TRUE(send(Release).activated(*button));
}

UNIT_TEST_F(ControlsInput, TreeOrderFollowsMovesAndExplicitOrderKeepsAnImplicitTail)
{
    const auto header = controls.add(controls.root(), ui::Group{});
    const auto reset = controls.add(controls.root(), ui::Button{.text = "Reset"});
    ASSERT_TRUE(header && reset);
    const auto save = controls.add(*header, ui::Button{.text = "Save"});
    const auto undo = controls.add(*header, ui::Button{.text = "Undo"});
    ASSERT_TRUE(save && undo);
    ASSERT_TRUE(controls.arrange(*save, First));
    ASSERT_TRUE(controls.arrange(*undo, Second));
    ASSERT_TRUE(controls.arrange(*reset, Third));
    tab(*save);
    ASSERT_TRUE(controls.move(*reset, *header, *undo));
    tab(*reset);
    tab(*undo);
    ASSERT_TRUE(controls.setTabOrder(std::array{*reset}));
    EXPECT_FALSE(controls.setTabOrder(std::array{*save, *save}));
    EXPECT_FALSE(controls.setTabOrder(std::array{*header}));
    EXPECT_FALSE(controls.setTabOrder(std::array{ui::ControlId{}}));
    EXPECT_EQ(controls.tabOrder(), std::vector{*reset});
    tab(*reset);
    tab(*save);
    ASSERT_TRUE(controls.remove(*save));
    EXPECT_FALSE(controls.interaction().focused);
    tab(*undo);
    ASSERT_TRUE(controls.remove(*reset));
    EXPECT_TRUE(std::empty(controls.tabOrder()));
    EXPECT_FALSE(controls.setTabOrder(std::array{*reset}));
    ASSERT_TRUE(controls.setTabOrder({}));
    tab(*undo, Mod::Shift);
}

UNIT_TEST_F(ControlsInput, RemovingAFocusedRadioGroupContinuesFromTheGapBetweenItsNeighbors)
{
    const auto save = controls.add(controls.root(), ui::Button{.text = "Save"});
    const auto tools = controls.add(controls.root(), ui::ChoiceGroup{.name = "Tool", .items = {{.text = "A"}, {.text = "B"}}, .selected = 1});
    const auto undo = controls.add(controls.root(), ui::Button{.text = "Undo"});
    ASSERT_TRUE(save && tools && undo);
    ASSERT_TRUE(controls.arrange(*save, First));
    ASSERT_TRUE(controls.arrange(*tools, Second));
    ASSERT_TRUE(controls.arrange(*undo, Third));
    tab(*save);
    tab({.id = *tools, .item = 1});
    ASSERT_TRUE(controls.remove(*tools));
    tab(*undo);
}

UNIT_TEST_F(ControlsInput, LeaveReportsDirectionalExitsAndAllowsReentryWithZeroOneAndTwoStops)
{
    EXPECT_FALSE(key(Key::Tab).handled);
    controls.setTabPolicy(ui::TabPolicy::Leave);
    exitTab(ui::TabExit::Forward);
    exitTab(ui::TabExit::Backward);
    const auto save = controls.add(controls.root(), ui::Button{.text = "Save"});
    ASSERT_TRUE(save);
    ASSERT_TRUE(controls.arrange(*save, First));
    tab(*save);
    exitTab(ui::TabExit::Forward);
    tab(*save, Mod::Shift);
    exitTab(ui::TabExit::Backward);

    const auto undo = controls.add(controls.root(), ui::Button{.text = "Undo"});
    ASSERT_TRUE(undo);
    ASSERT_TRUE(controls.arrange(*undo, Second));
    tab(*save);
    tab(*undo);
    const auto exit = send(Keyboard{.key = Key::Tab});
    EXPECT_EQ(exit.tabExit, ui::TabExit::Forward);
    const auto repeat = send(Keyboard{.key = Key::Tab, .repeat = true});
    EXPECT_FALSE(repeat.handled || controls.interaction().focused);
    EXPECT_FALSE(send(Keyboard{.type = Keyboard::Type::Released, .key = Key::Tab}).handled);

    for (const auto modifier : {Mod::Control, Mod::Alt, Mod::AltGr, Mod::Super})
    {
        const auto modified = key(Key::Tab, modifier);
        EXPECT_FALSE(modified.handled);
        EXPECT_EQ(modified.tabExit, ui::TabExit::None);
    }

    tab(*undo, Mod::Shift);
    tab(*save, Mod::Shift);
    ASSERT_TRUE(send(Keyboard{.key = Key::Enter}).handled);
    const auto duringPress = key(Key::Tab, Mod::Shift);
    EXPECT_TRUE(duringPress.handled);
    EXPECT_EQ(duringPress.tabExit, ui::TabExit::None);
    EXPECT_TRUE(send(Keyboard{.type = Keyboard::Type::Released, .key = Key::Enter}).activated(*save));
    exitTab(ui::TabExit::Backward);
}

UNIT_TEST_F(ControlsInput, FourButtonChoicesKeepSeparateStopsAndSkipUnavailableItems)
{
    const auto choices = controls.add(controls.root(), ui::ChoiceGroup{.name = "Range",
                                                                       .items = {{.text = "10"}, {.text = "20"}, {.text = "40"}, {.text = "80"}},
                                                                       .selected = 2,
                                                                       .mode = ui::ChoiceMode::Buttons});
    ASSERT_TRUE(choices);
    ASSERT_TRUE(controls.setItemLayout(*choices, ui::Row{.spacing = 5}));
    ASSERT_TRUE(controls.arrange(*choices, {0, 0, 191, 34}));
    EXPECT_FALSE(controls.arrange(*choices, {191, 0, 0, 34}));

    for (const auto index : std::views::iota(0UZ, 4UZ))
    {
        tab({.id = *choices, .item = index});
        const auto x = static_cast<float>(index) * 49;
        EXPECT_EQ(controls.bounds({.id = *choices, .item = index}), (fungl::Bounds{x, 0, x + 44, 34}));
        EXPECT_FALSE(key(Key::Right).handled);
    }

    const auto info = controls.info(*choices);
    ASSERT_TRUE(info);
    EXPECT_EQ(std::get<ui::ChoiceGroup>(info->value).selected, 2UZ);
    ASSERT_TRUE(controls.setEnabled({.id = *choices, .item = 1}, false));
    ASSERT_TRUE(controls.setVisible({.id = *choices, .item = 2}, false));
    tab({.id = *choices, .item = 0});
    tab({.id = *choices, .item = 3});
    EXPECT_FALSE(controls.focus(*choices, view));
    EXPECT_FALSE(controls.activate(*choices, view));
}

UNIT_TEST_F(ControlsInput, RadioArrowsFollowGridColumnsAndReflowWithoutRenumberingItems)
{
    constexpr auto inkF = 5UZ;
    constexpr auto inkG = 6UZ;
    constexpr auto inkH = 7UZ;
    const auto colors = controls.add(
        controls.root(),
        ui::ChoiceGroup{
            .name = "Ink",
            .items = {{.text = "A"}, {.text = "B"}, {.text = "C"}, {.text = "D"}, {.text = "E"}, {.text = "F"}, {.text = "G"}, {.text = "H"}},
            .selected = 1});
    ASSERT_TRUE(colors);
    ASSERT_TRUE(controls.arrange(*colors, {0, 0, 150, 120}));
    ASSERT_TRUE(controls.setItemLayout(*colors, ui::Grid{.columns = 3}));
    ASSERT_TRUE(controls.setEnabled({.id = *colors, .item = 4}, false));
    tab({.id = *colors, .item = 1});
    choose(*colors, Key::Down, inkH);
    choose(*colors, Key::Down, 1);
    choose(*colors, Key::Right, 2);
    choose(*colors, Key::Up, inkF);
    choose(*colors, Key::Left, 3);

    ASSERT_TRUE(controls.setVisible({.id = *colors, .item = 0}, false));
    ASSERT_TRUE(controls.setItemLayout(*colors, ui::Grid{.columns = 2}));
    // Columns now contain B,D,F,H and C,E,G. E is still disabled.
    choose(*colors, Key::Down, inkF);
    choose(*colors, Key::Right, inkG);
    choose(*colors, Key::Up, 2);
    ASSERT_TRUE(controls.setItemLayout(*colors, ui::Row{}));
    choose(*colors, Key::Up, 1);
    choose(*colors, Key::Up, inkH);
    choose(*colors, Key::Down, 1);
}

UNIT_TEST_F(ControlsInput, ProgrammaticSelectionMovesRadioFocusSilentlyAndRepeatsNeverSelectTwice)
{
    const auto tools = controls.add(
        controls.root(), ui::ChoiceGroup{.name = "Tool", .items = {{.text = "A"}, {.text = "B"}, {.text = "C"}}, .selected = std::nullopt});
    ASSERT_TRUE(tools);
    ASSERT_TRUE(controls.arrange(*tools, {0, 0, 150, 40}));
    const auto save = controls.add(controls.root(), ui::Button{.text = "Save"});
    ASSERT_TRUE(save);
    ASSERT_TRUE(controls.arrange(*save, Third));
    tab({.id = *tools, .item = 0});
    tab(*save);
    tab({.id = *tools, .item = 0});
    const auto first = controls.activate({.id = *tools, .item = 0}, view);
    ASSERT_TRUE(first && first->action);
    EXPECT_EQ(first->chosen(*tools), 0UZ);
    EXPECT_TRUE(first->action && !std::get<ui::Chosen>(*first->action).previous);
    const auto again = controls.activate({.id = *tools, .item = 0}, view);
    ASSERT_TRUE(again && again->action);
    EXPECT_TRUE(again->action && std::get<ui::Chosen>(*again->action).previous == 0UZ);
    EXPECT_EQ(again->chosen(*tools), 0UZ);
    EXPECT_FALSE(again->chosen(*save));

    ASSERT_TRUE(controls.setSelected(*tools, 1));
    const auto next = send(Keyboard{.key = Key::Right});
    EXPECT_EQ(next.chosen(*tools), 2UZ);
    const auto repeat = send(Keyboard{.key = Key::Right, .repeat = true});
    EXPECT_TRUE(repeat.handled);
    EXPECT_FALSE(repeat.action);
    EXPECT_TRUE(send(Keyboard{.type = Keyboard::Type::Released, .key = Key::Right}).handled);
    ASSERT_TRUE(controls.setSelected(*tools, std::nullopt));
    choose(*tools, Key::Right, 0);
    ASSERT_TRUE(controls.setEnabled({.id = *tools, .item = 2}, false));
    ASSERT_TRUE(controls.setSelected(*tools, 2));
    choose(*tools, Key::Right, 1);
}

UNIT_TEST_F(ControlsInput, SolidPanelCapturesOutsideItsBoxAndGivesPriorityToItsChildren)
{
    const auto panel = controls.add(controls.root(), ui::Panel{});
    ASSERT_TRUE(panel);
    ASSERT_TRUE(controls.arrange(*panel, {10, 10, 100, 90}));
    const auto child = controls.add(*panel, ui::Button{.text = "Close"});
    ASSERT_TRUE(child);
    ASSERT_TRUE(controls.arrange(*child, {10, 10, 80, 40}));
    const auto pressed = send(Press);
    EXPECT_TRUE(pressed.controlHit && pressed.controlHit->target == ui::Target{*child});
    EXPECT_TRUE(send(Release).activated(*child));

    constexpr fungl::Point margin{.x = 15, .y = 15};
    const auto grab = send(Mouse{.type = Mouse::Type::ButtonPressed, .position = margin, .button = Mouse::Button::Left});
    ASSERT_TRUE(grab.handled && grab.controlHit && grab.controlHit->enabled);
    EXPECT_TRUE(grab.controlHit && grab.controlHit->target == ui::Target{*panel});
    const auto outside = send(Mouse{.position = Outside});
    ASSERT_TRUE(outside.handled && outside.controlHit);
    EXPECT_TRUE(outside.controlHit && outside.controlHit->local == (fungl::Point{120, 20}));
    const auto drop = send(Release);
    EXPECT_TRUE(drop.handled);
    EXPECT_FALSE(drop.action);
    ASSERT_TRUE(controls.setEnabled(*panel, false));
    const auto blocked = send(Mouse{.type = Mouse::Type::ButtonPressed, .position = margin, .button = Mouse::Button::Left});
    EXPECT_TRUE(blocked.handled && blocked.controlHit && !blocked.controlHit->enabled);
}
