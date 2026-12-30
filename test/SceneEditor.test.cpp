#include "Test.h"

#include "../example/sceneeditor/SceneEditor.h"

namespace
{
    using Key = fungl::EventKeyboard::Key;
    constexpr fungl::Size Size{.width = 400, .height = 300};
    constexpr fungl::Point Center{.x = 200, .y = 150};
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
