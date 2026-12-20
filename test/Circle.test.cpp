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
    constexpr fungl::Circle circle{.center = {-3.5f, 8}, .radius = 12.5f, .color = {1, 0.5f, 0, 0.75f}};
    list_.draw(circle);
    ASSERT_FALSE(std::empty(list_.triangles()));

    for (const auto& [center, a, b] : list_.triangles())
    {
        test::expectVertex(center, {circle.center.x, circle.center.y, circle.color});
        EXPECT_FLOAT_EQ(std::hypot(a.x - center.x, a.y - center.y), circle.radius);
        EXPECT_FLOAT_EQ(std::hypot(b.x - center.x, b.y - center.y), circle.radius);
        test::expectColor(a.color, circle.color);
        test::expectColor(b.color, circle.color);
    }
}

UNIT_TEST_F(Circle, IncreasesDetailWithRadiusUpToTheSegmentLimit)
{
    list_.draw(fungl::Circle{.radius = 2});
    const auto small = std::size(list_.triangles());
    EXPECT_GE(small, 4u);

    list_.clear();
    list_.draw(fungl::Circle{.radius = 200});
    EXPECT_GT(std::size(list_.triangles()), small);

    list_.clear();
    list_.draw(fungl::Circle{.radius = 1'000'000});
    EXPECT_EQ(std::size(list_.triangles()), 1024u);
}

UNIT_TEST_F(Circle, IgnoresInvalidRadii)
{
    list_.draw(fungl::Circle{});
    list_.draw(fungl::Circle{.radius = -1});
    list_.draw(fungl::Circle{.radius = std::numeric_limits<float>::quiet_NaN()});
    EXPECT_TRUE(std::empty(list_.triangles()));
}

UNIT_TEST_F(Circle, KeepsTheOutlineInsideTheRadius)
{
    constexpr fungl::Outline outline{.color = {1, 0, 0, 0.5f}, .thickness = 2.5f};
    list_.draw(fungl::Circle{.center = {3, -2}, .radius = 10, .outline = outline});
    float closest = 10;
    float farthest{};

    for (const auto& v : list_.triangles() | std::views::join)
    {
        const float distance = std::hypot(v.x - 3, v.y + 2);

        if (v.color.a == outline.color.a)
        {
            test::expectColor(v.color, outline.color);
            closest = std::min(closest, distance);
            farthest = std::max(farthest, distance);
        }
        else
        {
            EXPECT_LE(distance, 7.5f + 1e-5f);
        }
    }

    EXPECT_NEAR(closest, 7.5f, 1e-5f);
    EXPECT_NEAR(farthest, 10, 1e-5f);
}
