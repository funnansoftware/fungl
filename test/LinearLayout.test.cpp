#include "Test.h"

#include "../example/instrumentpanel/LinearLayout.h"

namespace
{
    using fungl::Bounds;
    using fungl::Point;
    using panel::LayoutSize;
    using panel::LinearLayout;
    using Align = LinearLayout::Align;
    using Direction = LinearLayout::Direction;

    constexpr std::array Children{
        LayoutSize{.minimum = {.x = 10, .y = 8}, .preferred = {.x = 30, .y = 12}, .maximum = {.x = 40, .y = 16}},
        LayoutSize{.minimum = {.x = 20, .y = 4}, .preferred = {.x = 30, .y = 10}, .maximum = {.x = 60, .y = 20}},
    };
    constexpr LinearLayout::Padding Insets{.left = 2, .top = 3, .right = 6, .bottom = 7};
    constexpr LinearLayout Row{.padding = Insets, .spacing = 4};
    constexpr LinearLayout Column{.direction = Direction::Column, .padding = Insets, .spacing = 4, .main = Align::Center, .cross = Align::End};
}

UNIT_TEST(LinearLayout, EmptyRowMeasuresOnlyPadding)
{
    constexpr std::array<LayoutSize, 0> empty{};
    constexpr Point padding{.x = 8, .y = 10};
    const auto size = Row.measure(empty);
    EXPECT_EQ(size.minimum, padding);
    EXPECT_EQ(size.preferred, padding);
    EXPECT_EQ(size.maximum, padding);
    EXPECT_TRUE(std::empty(Row.arrange({}, empty)));
}

UNIT_TEST(LinearLayout, MeasurementSumsTheMainAxisAndTakesTheLargestCrossExtent)
{
    const auto row = Row.measure(Children);
    EXPECT_EQ(row.minimum, (Point{.x = 42, .y = 18}));
    EXPECT_EQ(row.preferred, (Point{.x = 72, .y = 22}));
    EXPECT_EQ(row.maximum, (Point{.x = 112, .y = 30}));

    const auto column = Column.measure(Children);
    EXPECT_EQ(column.minimum, (Point{.x = 28, .y = 26}));
    EXPECT_EQ(column.preferred, (Point{.x = 38, .y = 36}));
    EXPECT_EQ(column.maximum, (Point{.x = 68, .y = 50}));
}

UNIT_TEST(LinearLayout, ChildrenShareShortageAndSurplusInProportionToTheirCapacity)
{
    // Each width is halfway from preferred to the corresponding limit.
    constexpr Bounds narrow{.right = 57, .bottom = 20};
    constexpr Bounds wide{.right = 92, .bottom = 20};
    const auto [smallLeft, smallRight] = Row.arrange(narrow, Children);
    EXPECT_EQ(smallLeft, (Bounds{.left = 2, .top = 3, .right = 22, .bottom = 13}));
    EXPECT_EQ(smallRight, (Bounds{.left = 26, .top = 3, .right = 51, .bottom = 13}));

    const auto [largeLeft, largeRight] = Row.arrange(wide, Children);
    EXPECT_EQ(largeLeft, (Bounds{.left = 2, .top = 3, .right = 37, .bottom = 13}));
    EXPECT_EQ(largeRight, (Bounds{.left = 41, .top = 3, .right = 86, .bottom = 13}));
}

UNIT_TEST(LinearLayout, ColumnCentersTheGroupAndAlignsEachRightEdgeAfterReachingMaximumSize)
{
    constexpr Bounds area{.left = -2, .top = 5, .right = 86, .bottom = 75};
    const auto [top, bottom] = Column.arrange(area, Children);
    EXPECT_EQ(top, (Bounds{.left = 40, .top = 18, .right = 80, .bottom = 34}));
    EXPECT_EQ(bottom, (Bounds{.left = 20, .top = 38, .right = 80, .bottom = 58}));
}

UNIT_TEST(LinearLayout, BelowMinimumTheGapAndChildrenShrinkTogetherInsideThePadding)
{
    constexpr Bounds half{.right = 25, .bottom = 16};
    const auto [left, right] = Row.arrange(half, Children);
    EXPECT_EQ(left, (Bounds{.left = 2, .top = 3, .right = 7, .bottom = 9}));
    EXPECT_EQ(right, (Bounds{.left = 9, .top = 3, .right = 19, .bottom = 9}));

    constexpr Bounds onlyPadding{.right = 8, .bottom = 16};

    for (const auto area : {onlyPadding, Bounds{}})
    {
        const auto [first, last] = Row.arrange(area, Children);
        EXPECT_TRUE(first.empty());
        EXPECT_TRUE(last.empty());
    }
}

UNIT_TEST(LinearLayout, FractionalWidthsKeepSharedEdgesAndExcludeTheOuterEdge)
{
    constexpr auto cell = LayoutSize::fixed({.x = 100, .y = 8});
    constexpr Bounds area{.right = 25, .bottom = 8};
    const auto [first, middle, last] = LinearLayout{}.arrange(area, std::array{cell, cell, cell});
    EXPECT_EQ(first.right, middle.left);
    EXPECT_EQ(middle.right, last.left);
    EXPECT_TRUE(area.encloses(last));
    EXPECT_FALSE(last.contains({.x = area.right}));
}

UNIT_TEST(LinearLayout, MeasuredButtonRowFitsItsAssignedColumnSlot)
{
    constexpr LinearLayout buttons{.spacing = 2};
    constexpr std::array controls{LayoutSize::fixed({.x = 8, .y = 6}), LayoutSize::fixed({.x = 12, .y = 6})};
    constexpr LinearLayout stack{.direction = Direction::Column, .spacing = 4, .main = Align::End};
    constexpr auto heading = LayoutSize::fixed({.x = 30, .y = 10});
    constexpr Bounds area{.right = 40, .bottom = 36};
    const auto [title, slot] = stack.arrange(area, std::array{heading, buttons.measure(controls)});
    EXPECT_EQ(title, (Bounds{.left = 5, .top = 16, .right = 35, .bottom = 26}));
    const auto [first, last] = buttons.arrange(slot, controls);
    EXPECT_EQ(first, (Bounds{.left = 9, .top = 30, .right = 17, .bottom = 36}));
    EXPECT_EQ(last, (Bounds{.left = 19, .top = 30, .right = 31, .bottom = 36}));
}
