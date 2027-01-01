#include "Test.h"

import std;
import fungl;
import fungl.scene;
import fungl.ui;

#include "support/AllocationFailure.h"

namespace
{
    namespace ui = fungl::ui;

    auto AddSelector(ui::Controls& controls) -> std::expected<ui::ControlId, fungl::Error>
    {
        return controls.add(controls.root(), ui::ChoiceGroup{.name = "Tools", .items = {{.text = "Draw"}, {.text = "Erase"}}});
    }

    auto AddNestedButton(ui::Controls& controls) -> std::expected<ui::ControlId, fungl::Error>
    {
        return fungl::update(controls,
                             [&](ui::Update& widgets)
                             {
                                 constexpr int depth = 24;
                                 constexpr float cornerRadius = 3;
                                 auto parent = controls.root();

                                 for (int i = 0; i < depth; ++i)
                                 {
                                     const auto group = widgets.add(parent, ui::Group{});
                                     std::ignore = widgets.add(parent, ui::Label{});
                                     widgets.setStyle(group, {.cornerRadius = cornerRadius});
                                     parent = group;
                                 }

                                 return widgets.add(parent, ui::Button{.text = "Save"});
                             });
    }

    auto CheckRetry(ui::Controls& controls) -> void
    {
        const auto added = AddSelector(controls);
        ASSERT_TRUE(added);
        EXPECT_TRUE(controls.contains(*added));
        const auto retry = controls.children(controls.root());
        ASSERT_TRUE(retry);
        EXPECT_EQ(*retry, std::vector{*added});
    }

    auto CheckFailure(std::size_t ordinal) -> void
    {
        SCOPED_TRACE(ordinal);
        fungl::scene::Scene scene;
        ui::Controls controls{scene};
        ASSERT_TRUE(test::ThrowsBadAlloc([&] { std::ignore = AddSelector(controls); }, ordinal));
        EXPECT_TRUE(std::empty(scene));
        EXPECT_TRUE(std::empty(scene.renderList()));
        const auto children = controls.children(controls.root());
        ASSERT_TRUE(children);
        EXPECT_TRUE(std::empty(*children));
        CheckRetry(controls);
    }
}

UNIT_TEST(ControlsAllocation, InsertionCanRetryAtEveryAllocationWithoutPublishingPartialControls)
{
    if (test::NewContainersAllocate())
    {
        GTEST_SKIP() << "Containers allocate in noexcept constructors";
    }

    fungl::scene::Scene scene;
    ui::Controls controls{scene};
    const auto count = test::CountAllocations([&] { std::ignore = AddSelector(controls); });
    ASSERT_GT(count, 0UZ);

    for (auto ordinal = 1UZ; ordinal <= count; ++ordinal)
    {
        CheckFailure(ordinal);
    }
}

UNIT_TEST(ControlsAllocation, RejectsAFailedThemeInsertionBeforeChangingDescendants)
{
    if (test::NewContainersAllocate())
    {
        GTEST_SKIP() << "Containers allocate in noexcept constructors";
    }

    fungl::scene::Scene scene;
    ui::Controls controls{scene};
    const auto root = controls.root();
    const auto button = AddNestedButton(controls);
    ASSERT_TRUE(button);
    const auto original = controls.style(*button);
    ASSERT_TRUE(original);
    constexpr ui::Style theme{.fontSize = 17.0F};
    const auto insert = [&] { std::ignore = controls.setStyle(root, ui::PaintKind::Button, theme); };
    EXPECT_TRUE(test::ThrowsBadAlloc(insert));
    EXPECT_EQ(controls.style(*button), *original);
    const auto unchanged = controls.info(root);
    ASSERT_TRUE(unchanged && std::empty(unchanged->stylesByKind));
}

UNIT_TEST(ControlsAllocation, PropagatesCommittedThemeChangesWithoutAllocatingDuringTraversal)
{
    if (test::NewContainersAllocate())
    {
        GTEST_SKIP() << "Containers allocate in noexcept constructors";
    }

    fungl::scene::Scene scene;
    ui::Controls controls{scene};
    const auto root = controls.root();
    const auto button = AddNestedButton(controls);
    ASSERT_TRUE(button && controls.setStyle(root, ui::PaintKind::Button, {.fontSize = 17.0F}));
    constexpr float fontSize = 22;
    const auto count = test::CountAllocations(
        [&]
        {
            std::ignore = controls.setStyle(root, ui::PaintKind::Button, {.fontSize = fontSize});
            std::ignore = controls.setPalette(root, {.foreground = fungl::Color{.r = 1}});
        });
    EXPECT_EQ(count, 0UZ);
    const auto style = controls.style(*button);
    const auto palette = controls.palette(*button);
    ASSERT_TRUE(style && palette);
    EXPECT_EQ(style->fontSize, fontSize);
    EXPECT_EQ(palette->foreground, (fungl::Color{.r = 1}));
}

UNIT_TEST(ControlsAllocation, UnchangedSyncSkipsMappingDrawingsThroughNestedCameras)
{
    if (test::NewContainersAllocate())
    {
        GTEST_SKIP() << "Containers allocate in noexcept constructors";
    }

    fungl::scene::Scene scene;
    ui::Controls controls{scene};
    constexpr fungl::Size size{.width = 200, .height = 140};
    constexpr fungl::Bounds box{.right = 100, .bottom = 40};
    const ui::View view{.size = size, .mapping = fungl::ViewMapping{size}};
    const auto toggle = fungl::update(scene, controls,
                                      [&](fungl::scene::Update& nodes, ui::Update& widgets)
                                      {
                                          const auto outer = nodes.addGroup(scene.root());
                                          const auto inner = nodes.addGroup(outer);
                                          nodes.setCamera(outer, fungl::Camera{.zoom = 2});
                                          nodes.setCamera(inner, fungl::Camera{.zoom = 3});
                                          const auto id = widgets.add(inner, ui::Toggle{.text = "Pause"});
                                          widgets.arrange(id, box);
                                          return id;
                                      });
    ASSERT_TRUE(toggle);
    ASSERT_TRUE(controls.sync(view));
    bool ok{};
    // Recomputing the mapping would allocate the nested camera path.
    const auto count = test::CountAllocations(
        [&]
        {
            ok = controls.setText(*toggle, "Pause") && controls.setEnabled(*toggle, true) && controls.setChecked(*toggle, false)
                 && controls.setPalette(*toggle, {}) && controls.arrange(*toggle, box) && controls.sync(view);
        });
    EXPECT_TRUE(ok);
    EXPECT_EQ(count, 0UZ);
}
