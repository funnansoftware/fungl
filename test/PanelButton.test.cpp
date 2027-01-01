#include "Test.h"

import fungl.scene;

#include "../example/instrumentpanel/Drawing.h"
#include "../example/instrumentpanel/PanelButton.h"

namespace
{
    namespace ui = fungl::ui;
    using Mouse = fungl::EventMouse;
    constexpr fungl::Bounds Range{.left = 10, .top = 10, .right = 54, .bottom = 44};

    auto ExpectRangeHits(ui::Controls& controls, const ui::View& view, ui::ControlId id) -> void
    {
        const auto move = [&](fungl::Point point) { return controls.route(Mouse{.position = point}, view); };
        const auto corner = move({.x = Range.left, .y = Range.top});
        EXPECT_TRUE(corner && corner->controlHit && corner->controlHit->target.id == id);
        const auto right = move({.x = Range.right, .y = Range.top});
        EXPECT_TRUE(right && !right->controlHit);
        const auto bottom = move({.x = Range.left, .y = Range.bottom});
        EXPECT_TRUE(bottom && !bottom->controlHit);
    }
}

UNIT_TEST(PanelButton, RearrangingAndRelabelingMovesTheSamePickableLeaf)
{
    constexpr fungl::Size size{.width = 300, .height = 100};
    constexpr fungl::Bounds initial{.left = 10, .top = 10, .right = 100, .bottom = 50};
    constexpr fungl::Bounds moved{.left = 150, .top = 30, .right = 270, .bottom = 70};
    constexpr fungl::Point oldCenter{.x = 55, .y = 30};
    constexpr fungl::Point nearRightEdge{.x = 265, .y = 50};
    const ui::View view{.size = size, .mapping = fungl::ViewMapping{size}};
    fungl::scene::Scene scene;
    ui::Controls controls{scene};
    const auto pause = controls.add(scene.root(), ui::Toggle{.text = "PAUSE", .name = "Pause"});
    ASSERT_TRUE(pause);
    ASSERT_TRUE(controls.setPainter(*pause, panel::PanelButton{.normal = panel::White, .selected = panel::Amber}));
    ASSERT_TRUE(controls.arrange(*pause, initial));
    ASSERT_TRUE(controls.layout(view));
    const auto before = scene.pick(oldCenter, size, view.mapping);
    ASSERT_TRUE(before);
    const auto nodes = std::size(scene);
    ASSERT_TRUE(controls.setText(*pause, "RESUME"));
    ASSERT_TRUE(controls.setChecked(*pause, true));
    ASSERT_TRUE(controls.arrange(*pause, moved));
    const auto report = controls.sync(view);
    ASSERT_TRUE(report && std::empty(report->failures));
    EXPECT_EQ(std::size(scene), nodes);
    EXPECT_FALSE(scene.pick(oldCenter, size, view.mapping));
    const auto after = scene.pick(nearRightEdge, size, view.mapping, [&](auto id, auto) { return id == before->id; });
    EXPECT_TRUE(after);
}

UNIT_TEST(PanelButton, InteractionFeedbackKeepsTheSameNodeAndHitArea)
{
    constexpr fungl::Size size{.width = 64, .height = 54};
    const ui::View view{.size = size, .mapping = fungl::ViewMapping{size}};
    fungl::scene::Scene scene;
    ui::Controls controls{scene};
    const auto range = controls.add(scene.root(), ui::ChoiceGroup{.name = "Radar range", .items = {{.text = "40", .name = "40 nautical miles"}}});
    ASSERT_TRUE(range);
    ASSERT_TRUE(controls.setPainter(*range, panel::PanelButton{.normal = panel::Mint, .selected = panel::Mint}));
    ASSERT_TRUE(controls.arrange(*range, Range));
    ASSERT_TRUE(controls.layout(view));
    const auto original = scene.pick({.x = Range.left, .y = Range.top}, size, view.mapping);
    ASSERT_TRUE(original);

    for (const auto active : {false, true})
    {
        ASSERT_TRUE(controls.setSelected(*range, active ? std::optional{0UZ} : std::nullopt));
        ASSERT_EQ(controls.focus({*range, 0}, view), true);
        const auto focused = controls.sync(view);
        ASSERT_TRUE(focused && std::empty(focused->failures));
        ExpectRangeHits(controls, view, *range);
        ASSERT_TRUE(controls.route(fungl::EventKeyboard{.key = fungl::EventKeyboard::Key::Enter}, view));
        const auto pressed = controls.sync(view);
        ASSERT_TRUE(pressed && std::empty(pressed->failures));
        EXPECT_TRUE(original && scene.bounds(original->id, size, view.mapping) == Range);
        ExpectRangeHits(controls, view, *range);
        ASSERT_TRUE(
            controls.route(fungl::EventKeyboard{.type = fungl::EventKeyboard::Type::Released, .key = fungl::EventKeyboard::Key::Enter}, view));
    }
}
