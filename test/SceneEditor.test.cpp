#include "Test.h"

#include "../example/sceneeditor/SceneEditor.h"

namespace
{
    using Key = fungl::EventKeyboard::Key;
    using Mouse = fungl::EventMouse;
    using Touch = fungl::EventTouch;
    constexpr fungl::Size Size{.width = 400, .height = 300};
    constexpr fungl::Point Center{.x = 200, .y = 150};
    constexpr fungl::Point Right{.x = 40};
    constexpr fungl::Point Down{.y = 40};

    struct SceneEditorTouch : ::testing::Test
    {
        static constexpr fungl::Camera Camera{.position = fungl::Point{}, .zoom = 2};
        static constexpr fungl::Viewport Pane{.position = {.x = 20, .y = 40}, .size = {.width = 360, .height = 220}};
        const fungl::ViewMapping view = fungl::ViewMapping{Size}.nested({.viewport = Pane, .camera = Camera});
        SceneEditor editor;
        fungl::InputState input;
        fungl::scene::NodeId card;

        auto send(Touch event) -> void
        {
            input.handleEvent(event);
            const auto result = editor.touch(event, input, Size, view);
            ASSERT_TRUE(result) << result.error().message;
        }

        auto mouse(Mouse event) -> void
        {
            const auto result = editor.mouse(event, Size, view);
            ASSERT_TRUE(result) << result.error().message;
        }

        auto expectAt(fungl::Point local, const fungl::Point& pointer) const -> void
        {
            const auto node = editor.scene.node(card);
            ASSERT_TRUE(node) << node.error().message;
            constexpr float tolerance = 0.001F;
            EXPECT_NEAR(fungl::Distance(Center + (node->worldTransform.apply(local) * Camera.zoom), pointer), 0, tolerance);
        }

    protected:
        auto SetUp() -> void override
        {
            constexpr fungl::Rectangle box{.position = {.x = -40, .y = -40}, .size = {.width = 80, .height = 80}};
            const auto id = editor.scene.add(editor.scene.root(), box);
            ASSERT_TRUE(id) << id.error().message;
            card = *id;
        }
    };
}

UNIT_TEST(SceneEditor, TransparentCornersSelectTheCardBelowAndEditsChangeTheNextPick)
{
    SceneEditor editor;
    const fungl::ViewMapping view{Size};
    constexpr int side = SceneEditor::Radius * 2;
    constexpr fungl::Rectangle square{.position = Center - fungl::Point{.x = SceneEditor::Radius, .y = SceneEditor::Radius},
                                      .size = {.width = side, .height = side}};
    const auto card = editor.scene.add(editor.scene.root(), square);
    ASSERT_TRUE(card);
    const auto sticker = editor.scene.add(editor.scene.root(),
                                          fungl::Rectangle{.position = {.x = -SceneEditor::Radius, .y = -SceneEditor::Radius}, .size = square.size});
    ASSERT_TRUE(sticker);
    editor.sticker = *sticker;
    ASSERT_TRUE(editor.scene.setTransform(*sticker, fungl::Transform2D::translation(Center)));
    editor.press(Center, Size, view);
    EXPECT_EQ(editor.selected, *sticker);
    editor.press(square.position, Size, view);
    EXPECT_EQ(editor.selected, *card);
    ASSERT_TRUE(editor.command(Key::F));
    editor.press(Center, Size, view);
    EXPECT_EQ(editor.selected, *card);
    ASSERT_TRUE(editor.command(Key::H));
    EXPECT_FALSE(editor.selected);
    editor.press(Center, Size, view);
    EXPECT_EQ(editor.selected, *sticker);
    ASSERT_TRUE(editor.command(Key::A));
    editor.press(Center, Size, view);
    EXPECT_EQ(editor.selected, *card);
    editor.press({}, Size, view);
    EXPECT_FALSE(editor.selected);
}

UNIT_TEST(SceneEditor, DragKeepsTheGrabbedLocalPointUnderThePointerAfterRotation)
{
    SceneEditor editor;
    constexpr fungl::Viewport pane{.position = {.x = 20, .y = 10}, .size = {.width = 300, .height = 200}};
    constexpr fungl::Camera camera{.position = fungl::Point{}, .zoom = 2};
    const auto view = fungl::ViewMapping{Size}.nested({.viewport = pane, .camera = camera});
    constexpr fungl::Rectangle card{.size = {.width = 100, .height = 100}};
    const auto id = editor.scene.add(editor.scene.root(), card);
    ASSERT_TRUE(id);
    constexpr fungl::Point paneCenter{.x = 170, .y = 110};
    constexpr fungl::Point grab{.x = 24, .y = 36};
    constexpr auto pointer = paneCenter + (grab * camera.zoom);
    editor.press(pointer, Size, view);
    ASSERT_TRUE(editor.command(Key::R));
    ASSERT_TRUE(editor.drag(Center, Size, view));
    ASSERT_TRUE(editor.drag({}, Size, view));
    editor.endDrag();
    ASSERT_TRUE(editor.drag(pointer, Size, view));
    const auto node = editor.scene.node(*id);
    ASSERT_TRUE(node);
    const auto point = node->worldTransform.apply(grab);
    constexpr auto destination = (Center - paneCenter) / camera.zoom;
    EXPECT_FLOAT_EQ(point.x, destination.x);
    EXPECT_FLOAT_EQ(point.y, destination.y);
    EXPECT_NE(node->localTransform.xy, 0);
}

UNIT_TEST_F(SceneEditorTouch, PanPinchAndTurnKeepBothGrabbedPointsUnderTheFingers)
{
    using enum Touch::Type;
    send({.position = Center});
    EXPECT_EQ(editor.selected, card);
    send({.type = Moved, .position = {}});
    expectAt({}, Center);
    send({.type = Moved, .position = Center - Right});
    send({.finger = 1, .position = Center});
    expectAt({}, Center - Right);

    // A horizontal span of 40 becomes a vertical span of 80 around a new midpoint.
    input.beginFrame();
    send({.type = Moved, .position = Center - Down});
    send({.type = Moved, .finger = 1, .position = Center + Down});
    expectAt({}, Center - Down);
    expectAt(Right / Camera.zoom, Center + Down);
    expectAt(Down / Camera.zoom, Center - Down - (2 * Right));

    send({.type = Released, .position = Center - Down});
    expectAt({}, Center - Down);
    send({.type = Released, .finger = 1, .position = Center + Down + Right});
    expectAt({}, Center - Down + Right);

    // Reusing a finger ID in the same poll starts a fresh grab.
    send({.finger = 1, .position = Center - Down + Right});
    send({.type = Moved, .finger = 1, .position = Center});
    expectAt({}, Center);
}

UNIT_TEST_F(SceneEditorTouch, RepeatedPressReanchorsTheSameFinger)
{
    send({.position = Center});
    send({.position = Center + Right});
    expectAt({}, Center);
    send({.type = Touch::Type::Moved, .position = Center + Right + Down});
    expectAt({}, Center + Down);
}

UNIT_TEST_F(SceneEditorTouch, LiftingStationaryFingersPreservesTheExactRotation)
{
    send({.position = Center - Right});
    ASSERT_TRUE(editor.command(Key::R));
    const auto before = editor.scene.node(card);
    ASSERT_TRUE(before);
    send({.finger = 1, .position = Center + Down});
    send({.type = Touch::Type::Released, .finger = 1, .position = Center + Down});
    send({.type = Touch::Type::Released, .position = Center - Right});
    const auto after = editor.scene.node(card);
    ASSERT_TRUE(after);
    EXPECT_EQ(before->localTransform, after->localTransform);
}

UNIT_TEST_F(SceneEditorTouch, PinchLimitsPreserveTheMovingMidpoint)
{
    using enum Touch::Type;
    send({.position = Center - (Right / 2)});
    send({.finger = 1, .position = Center + (Right / 2)});

    constexpr fungl::Point wide{.x = 120};
    constexpr float maxScale = 4;
    send({.type = Moved, .position = Center + Down - wide});
    send({.type = Moved, .finger = 1, .position = Center + Down + wide});
    expectAt({}, Center + Down);
    expectAt(Right / Camera.zoom, Center + Down + (maxScale * Right));

    constexpr fungl::Point narrow{.x = 4};
    constexpr float minScale = 0.25F;
    send({.type = Moved, .position = Center - narrow});
    send({.type = Moved, .finger = 1, .position = Center + narrow});
    expectAt({}, Center);
    expectAt(Right / Camera.zoom, Center + (minScale * Right));
}

UNIT_TEST_F(SceneEditorTouch, ReplacingAFingerReanchorsWithoutMovingTheCard)
{
    using enum Touch::Type;
    send({.position = Center});
    send({.finger = 1, .position = Center + Right});
    send({.device = 1, .finger = 1, .position = Center - Right});
    send({.type = Moved, .device = 1, .finger = 1, .position = Center - Down});
    send({.finger = 2, .position = Center - Right});
    send({.type = Moved, .finger = 2, .position = Center + Down});
    send({.type = Released, .position = Center});
    expectAt({}, Center);
    send({.type = Moved, .finger = 2, .position = Center - Right + (2 * Down)});
    expectAt({}, Center - Right);
    expectAt(Right / Camera.zoom, Center + Right);

    // Canceling the replacement ends the whole gesture without applying the cancel position.
    send({.type = Canceled, .finger = 2, .position = Center});
    send({.type = Moved, .finger = 1, .position = Center});
    expectAt({}, Center - Right);
}

UNIT_TEST_F(SceneEditorTouch, CoincidentFingersCannotCollapseTheCardAndEndingTheDragStopsMotion)
{
    using enum Touch::Type;
    send({.position = Center});
    send({.finger = 1, .position = Center});
    send({.type = Moved, .finger = 1, .position = Center + Right});
    send({.type = Moved, .finger = 1, .position = Center});
    const auto before = editor.scene.node(card);
    ASSERT_TRUE(before);
    EXPECT_TRUE(before->localTransform.inverse());
    editor.endDrag();
    send({.type = Moved, .position = Center - Down});
    const auto after = editor.scene.node(card);
    ASSERT_TRUE(after);
    EXPECT_EQ(before->localTransform, after->localTransform);
}

UNIT_TEST_F(SceneEditorTouch, EmulatedPointersCannotSelectOrInterruptADrag)
{
    using enum Mouse::Type;
    constexpr auto left = Mouse::Button::Left;
    send({.position = Center, .synthetic = true});
    mouse({.type = ButtonPressed, .position = Center, .button = left, .synthetic = true});
    EXPECT_FALSE(editor.selected);

    send({.finger = 1, .position = Center});
    mouse({.type = Moved, .position = Center - Right, .synthetic = true});
    mouse({.type = ButtonReleased, .button = left, .synthetic = true});
    expectAt({}, Center);
    send({.type = Touch::Type::Moved, .finger = 1, .position = Center + Down});
    expectAt({}, Center + Down);
    send({.type = Touch::Type::Released, .finger = 1, .position = Center + Down});

    mouse({.type = ButtonPressed, .position = Center + Down, .button = left});
    mouse({.type = Moved, .position = Center + Right});
    mouse({.type = ButtonReleased, .button = left});
    expectAt({}, Center + Right);
}
