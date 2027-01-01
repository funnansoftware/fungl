#include "Test.h"

import std;
import fungl;
import fungl.scene;
import fungl.ui;

namespace
{
    namespace ui = fungl::ui;
    using fungl::Bounds;
    constexpr fungl::Size Size{.width = 400, .height = 200};
    constexpr Bounds Board{.left = 10, .top = 10, .right = 190, .bottom = 90};
    constexpr Bounds Strip{.left = 2, .top = 4, .right = 102, .bottom = 44};
    constexpr Bounds Moved{.left = 40, .top = 30, .right = 220, .bottom = 110};

    struct ControlLayout : testing::Test
    {
        fungl::scene::Scene scene;
        ui::Controls controls{scene};
        const ui::View view{.size = Size, .mapping = fungl::ViewMapping{Size}};
    };
}

UNIT_TEST_F(ControlLayout, KeepsSelectorEdgesLocalWhenMovingAnAncestor)
{
    auto board = controls.add(controls.root(), ui::Group{});
    ASSERT_TRUE(board);
    auto tools = controls.add(*board, ui::ChoiceGroup{.name = "Tools", .items = {{.text = "Pen"}, {.text = "Fill"}}});
    ASSERT_TRUE(tools);
    const ui::Target pen{.id = *tools, .item = 0};
    const ui::Target fill{.id = *tools, .item = 1};
    ASSERT_TRUE(controls.arrange(*board, Board));
    ASSERT_TRUE(controls.arrange(*tools, Strip));
    ASSERT_TRUE(controls.layout(view));
    EXPECT_EQ(controls.bounds(fill), (Bounds{.left = 62, .top = 14, .right = 112, .bottom = 54}));

    ASSERT_TRUE(controls.arrange(*board, Moved));
    EXPECT_FALSE(controls.bounds(fill));
    ASSERT_TRUE(controls.layout(view));
    EXPECT_EQ(controls.bounds(fill), (Bounds{.left = 92, .top = 34, .right = 142, .bottom = 74}));
    const auto target = [](const ui::ControlHit& hit) { return hit.target; };
    const auto edge = controls.route(fungl::EventMouse{.position = {.x = 92, .y = 50}}, view);
    ASSERT_TRUE(edge);
    EXPECT_EQ(edge->controlHit.transform(target), fill);

    ASSERT_TRUE(controls.arrange(*tools, {.left = 22, .top = 4, .right = 122, .bottom = 44}));
    const auto shifted = controls.route(fungl::EventMouse{.position = {.x = 92, .y = 50}}, view);
    ASSERT_TRUE(shifted);
    EXPECT_EQ(shifted->controlHit.transform(target), pen);
    ASSERT_TRUE(controls.setVisible(pen, false));
    EXPECT_FALSE(controls.bounds(fill));
    ASSERT_TRUE(controls.layout(view));
    EXPECT_EQ(controls.bounds(pen), Bounds{});
    EXPECT_EQ(controls.bounds(fill), (Bounds{.left = 62, .top = 34, .right = 162, .bottom = 74}));
}

UNIT_TEST_F(ControlLayout, CollapsesZeroMaximumGridCellsToAnEmptyBox)
{
    // Half the remaining span rounds differently from each edge of this cell.
    constexpr float padding = 8.4F;
    auto grid = controls.add(controls.root(), ui::Group{.layout = ui::Grid{.columns = 1, .padding = padding}});
    ASSERT_TRUE(grid);
    auto narrow = controls.add(*grid, ui::Group{});
    ASSERT_TRUE(narrow);
    ASSERT_TRUE(controls.arrange(*grid, {.right = 200, .bottom = 200}));

    for (const auto& policy : {ui::SizePolicy{.width = ui::fixed(0)}, ui::SizePolicy{.height = ui::fixed(0)}})
    {
        ASSERT_TRUE(controls.setSizePolicy(*narrow, policy));
        const auto placed = controls.layout(view);
        ASSERT_TRUE(placed) << placed.error().message;
        const auto box = controls.bounds(*narrow);
        ASSERT_TRUE(box) << box.error().message;
        EXPECT_TRUE(box->empty());
    }
}

UNIT_TEST_F(ControlLayout, InvalidatesOnlyTheAffectedLayoutBranchUntilPlacementSucceeds)
{
    auto board = controls.add(controls.root(), ui::Group{.layout = ui::Row{}});
    auto other = controls.add(controls.root(), ui::Group{});
    ASSERT_TRUE(board && other);
    auto caption = controls.add(*board, ui::Label{.text = "A"});
    auto slot = controls.add(*board, ui::Group{});
    ASSERT_TRUE(caption && slot);
    ASSERT_TRUE(controls.setSizePolicy(*slot, {.width = ui::expand()}));
    ASSERT_TRUE(controls.arrange(*board, Board));
    ASSERT_TRUE(controls.arrange(*other, Moved));
    ASSERT_TRUE(controls.layout(view));
    const auto prior = controls.bounds(*slot);
    ASSERT_TRUE(prior);

    ASSERT_TRUE(controls.setText(*caption, "Title"));
    EXPECT_FALSE(controls.bounds(*slot));
    EXPECT_EQ(controls.bounds(*other), Moved);
    auto invalid = view;
    invalid.scale = 0;
    EXPECT_FALSE(controls.layout(invalid));
    EXPECT_FALSE(controls.bounds(*slot));
    ASSERT_TRUE(controls.layout(view));
    const auto current = controls.bounds(*slot);
    ASSERT_TRUE(current);
    EXPECT_GT(current->left, prior->left);

    ASSERT_TRUE(controls.arrange(*other, Strip));
    EXPECT_FALSE(controls.bounds(*other));
    EXPECT_EQ(controls.bounds(*slot), *current);
    ASSERT_TRUE(controls.layout(view));
    EXPECT_EQ(controls.bounds(*other), Strip);
}

UNIT_TEST_F(ControlLayout, ResolvesAttachedBoundsAtTheHostAndRetriesFailedPlacement)
{
    auto host = scene.addGroup(scene.root());
    auto board = controls.add(controls.root(), ui::Group{});
    ASSERT_TRUE(host && board);
    auto overlay = controls.add(*board, ui::Group{});
    ASSERT_TRUE(overlay);
    constexpr Bounds initial{.right = 100, .bottom = 40};
    ASSERT_TRUE(controls.attach(*overlay, *host));
    ASSERT_TRUE(controls.arrange(*overlay, initial));
    ASSERT_TRUE(controls.arrange(*board, Board));
    ASSERT_TRUE(controls.layout(view));

    ASSERT_TRUE(controls.arrange(*board, Moved));
    EXPECT_EQ(controls.bounds(*overlay), initial);
    ASSERT_TRUE(controls.setVisible(*board, false));
    EXPECT_FALSE(controls.bounds(*overlay));
    ASSERT_TRUE(controls.layout(view));
    EXPECT_EQ(controls.bounds(*overlay), Bounds{});
    ASSERT_TRUE(controls.setVisible(*board, true));
    ASSERT_TRUE(controls.layout(view));
    EXPECT_EQ(controls.bounds(*overlay), initial);

    ASSERT_TRUE(scene.setTransform(*host, {.xx = std::numeric_limits<float>::max()}));
    ASSERT_TRUE(controls.arrange(*overlay, Strip));
    const auto result = controls.layout(view);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, fungl::ErrorCode::InvalidTransform);
    EXPECT_FALSE(controls.bounds(*overlay));
    ASSERT_TRUE(scene.setTransform(*host, {}));
    ASSERT_TRUE(controls.layout(view));
    EXPECT_EQ(controls.bounds(*overlay), Strip);
}
