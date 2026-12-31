#include "Test.h"

#include "../example/instrumentpanel/PanelButton.h"

namespace
{
    constexpr fungl::Bounds Range{.left = 10, .top = 10, .right = 54, .bottom = 44};

    auto ExpectRangeHits(const fungl::scene::Scene& scene, fungl::scene::NodeId original) -> void
    {
        constexpr fungl::Size size{.width = 64, .height = 54};
        const fungl::ViewMapping view{size};
        EXPECT_EQ(scene.bounds(original, size, view), Range);
        const auto corner = scene.pick({.x = Range.left, .y = Range.top}, size, view);
        EXPECT_TRUE(corner && corner->id == original);
        EXPECT_FALSE(scene.pick({.x = Range.right, .y = Range.top}, size, view));
        EXPECT_FALSE(scene.pick({.x = Range.left, .y = Range.bottom}, size, view));
    }
}

UNIT_TEST(PanelButton, RearrangingAndRelabelingMovesTheSamePickableLeaf)
{
    constexpr fungl::Size size{.width = 300, .height = 100};
    constexpr fungl::Bounds initial{.left = 10, .top = 10, .right = 100, .bottom = 50};
    constexpr fungl::Bounds moved{.left = 150, .top = 30, .right = 270, .bottom = 70};
    constexpr fungl::Point oldCenter{.x = 55, .y = 30};
    constexpr fungl::Point nearRightEdge{.x = 265, .y = 50};
    constexpr fungl::Color accent{.r = 1, .g = 0.5F};
    const fungl::ViewMapping view{size};
    fungl::scene::Scene scene;
    panel::PanelButton button;
    ASSERT_TRUE(button.arrange(scene, scene.root(), initial, "PAUSE", accent));
    const auto original = button.node();
    const auto before = scene.pick(oldCenter, size, view);
    EXPECT_TRUE(before && before->id == original);

    ASSERT_TRUE(button.arrange(scene, scene.root(), moved, "RESUME", accent, true));
    EXPECT_EQ(std::size(scene), 1U);
    EXPECT_FALSE(scene.pick(oldCenter, size, view));
    const auto after = scene.pick(nearRightEdge, size, view);
    EXPECT_TRUE(after && after->id == original);
}

UNIT_TEST(PanelButton, InteractionFeedbackKeepsTheSameNodeAndHitArea)
{
    using State = panel::PanelButton::State;
    constexpr std::array states{State{.hovered = true}, State{.pressed = true}, State{.focused = true},
                                State{.hovered = true, .pressed = true, .focused = true}, State{}};
    constexpr fungl::Color accent{.g = 1};
    fungl::scene::Scene scene;
    panel::PanelButton button;
    ASSERT_TRUE(button.arrange(scene, scene.root(), Range, "40", accent));
    const auto original = button.node();

    for (const bool active : {false, true})
    {
        for (const auto state : states)
        {
            ASSERT_TRUE(button.arrange(scene, scene.root(), Range, "40", accent, active, state));
            EXPECT_EQ(button.node(), original);
            ExpectRangeHits(scene, original);
        }
    }
}
