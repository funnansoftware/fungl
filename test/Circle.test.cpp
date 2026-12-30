#include "Test.h"

import std;
import fungl;

#include "support/ExpectVertex.h"

namespace
{
    static_assert(fungl::Drawable<fungl::Circle>);

    class Circle : public ::testing::Test
    {
    protected:
        fungl::DrawList list_;
    };
}

UNIT_TEST_F(Circle, FillsTheRequestedRadiusWithTheGivenColor)
{
    constexpr fungl::Circle circle{.center = {.x = -3.5F, .y = 8}, .radius = 12.5F, .color = {.r = 1, .g = 0.5F, .b = 0, .a = 0.75F}};
    list_.draw(circle);
    ASSERT_FALSE(std::empty(list_.triangles()));

    for (const auto& [center, a, b] : list_.triangles())
    {
        test::ExpectVertex(center, {.x = circle.center.x, .y = circle.center.y, .color = circle.color});
        EXPECT_FLOAT_EQ(std::hypot(a.x - center.x, a.y - center.y), circle.radius);
        EXPECT_FLOAT_EQ(std::hypot(b.x - center.x, b.y - center.y), circle.radius);
        test::ExpectColor(a.color, circle.color);
        test::ExpectColor(b.color, circle.color);
    }
}

UNIT_TEST_F(Circle, IncreasesDetailWithRadiusUpToTheSegmentLimit)
{
    constexpr fungl::Circle smallCircle{.radius = 2};
    constexpr fungl::Circle largeCircle{.radius = 200};
    constexpr fungl::Circle beyondLimit{.radius = 1'000'000};
    list_.draw(smallCircle);
    const auto small = std::size(list_.triangles());
    EXPECT_GE(small, 4U);

    list_.clear();
    list_.draw(largeCircle);
    EXPECT_GT(std::size(list_.triangles()), small);

    list_.clear();
    list_.draw(beyondLimit);
    EXPECT_EQ(std::size(list_.triangles()), 1024U);
}

UNIT_TEST_F(Circle, SmoothFillUsesOneQuadAtTheRequestedRadius)
{
    constexpr fungl::Circle circle{
        .center = {.x = -2.5F, .y = 3}, .radius = 200.25F, .color = {.r = 1, .g = 0.5F, .a = 0.75F}, .edges = fungl::EdgeMode::Smooth};
    list_.draw(circle);
    const auto triangles = list_.triangles();
    ASSERT_EQ(std::size(triangles), 2U);
    test::ExpectVertex(triangles.front().front(),
                       {.x = circle.center.x - circle.radius, .y = circle.center.y - circle.radius, .color = circle.color});
    EXPECT_FLOAT_EQ(triangles.front().back().x, circle.center.x + circle.radius);
    EXPECT_FLOAT_EQ(triangles.front().back().y, circle.center.y + circle.radius);
}

UNIT_TEST_F(Circle, IgnoresInvalidRadii)
{
    list_.draw(fungl::Circle{});
    list_.draw(fungl::Circle{.radius = -1});
    list_.draw(fungl::Circle{.radius = std::numeric_limits<float>::quiet_NaN()});
    list_.draw(fungl::Circle{.radius = -1, .edges = fungl::EdgeMode::Smooth});
    EXPECT_TRUE(std::empty(list_.triangles()));
}

UNIT_TEST_F(Circle, KeepsTheOutlineInsideTheRadius)
{
    constexpr fungl::Outline outline{.color = {.r = 1, .g = 0, .b = 0, .a = 0.5F}, .thickness = 2.5F};
    constexpr fungl::Circle circle{.center = {.x = 3, .y = -2}, .radius = 10, .outline = outline};
    constexpr float innerRadius = circle.radius - outline.thickness;
    list_.draw(circle);
    float closest = circle.radius;
    float farthest{};

    for (const auto& v : list_.triangles() | std::views::join)
    {
        const float distance = std::hypot(v.x - circle.center.x, v.y - circle.center.y);

        if (v.color.a == outline.color.a)
        {
            test::ExpectColor(v.color, outline.color);
            closest = std::min(closest, distance);
            farthest = std::max(farthest, distance);
        }
        else
        {
            EXPECT_LE(distance, innerRadius + 1e-5F);
        }
    }

    EXPECT_NEAR(closest, innerRadius, 1e-5F);
    EXPECT_NEAR(farthest, circle.radius, 1e-5F);
}
