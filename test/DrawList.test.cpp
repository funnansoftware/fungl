#include "Test.h"

import std;
import fungl;

#include "support/House.h"
#include "support/MutableDraw.h"
#include "support/NonVoidDraw.h"

namespace
{
    static_assert(fungl::Drawable<fungl::Triangle>);
    static_assert(fungl::Drawable<fungl::Rectangle>);
    static_assert(fungl::Drawable<test::House>);
    static_assert(!fungl::Drawable<fungl::Point>);
    static_assert(!fungl::Drawable<test::MutableDraw>);
    static_assert(!fungl::Drawable<test::NonVoidDraw>);

    auto expectVertex(const fungl::Vertex& actual, const fungl::Vertex& expected) -> void
    {
        EXPECT_FLOAT_EQ(actual.x, expected.x);
        EXPECT_FLOAT_EQ(actual.y, expected.y);
        EXPECT_FLOAT_EQ(actual.color.r, expected.color.r);
        EXPECT_FLOAT_EQ(actual.color.g, expected.color.g);
        EXPECT_FLOAT_EQ(actual.color.b, expected.color.b);
        EXPECT_FLOAT_EQ(actual.color.a, expected.color.a);
    }

    class DrawList : public ::testing::Test
    {
    protected:
        fungl::DrawList list_;
    };
}

UNIT_TEST_F(DrawList, PreservesVertexOrderAndColors)
{
    constexpr fungl::Vertex top{20, 0, {1, 0, 0}};
    constexpr fungl::Vertex left{0, 40, {0, 0, 1}};
    constexpr fungl::Vertex right{40, 40, {0, 1, 0}};
    list_.draw(fungl::Triangle{top, left, right});

    const auto triangles = list_.triangles();
    ASSERT_EQ(std::size(triangles), 1u);
    expectVertex(triangles[0][0], top);
    expectVertex(triangles[0][1], left);
    expectVertex(triangles[0][2], right);
}

UNIT_TEST_F(DrawList, CapturesRectangleGeometryAndFillAtDrawTime)
{
    constexpr fungl::Color fill{0.25f, 0.5f, 1, 0.75f};
    fungl::Rectangle rectangle{.position = {-2.5f, 3}, .size = {10, 5}, .color = fill};
    list_.draw(rectangle);
    rectangle.position = {};
    rectangle.color = {};

    const auto triangles = list_.triangles();
    ASSERT_EQ(std::size(triangles), 2u);
    expectVertex(triangles[0][0], {-2.5f, 3, fill});
    expectVertex(triangles[0][1], {7.5f, 3, fill});
    expectVertex(triangles[0][2], {7.5f, 8, fill});
    expectVertex(triangles[1][0], {-2.5f, 3, fill});
    expectVertex(triangles[1][1], {7.5f, 8, fill});
    expectVertex(triangles[1][2], {-2.5f, 8, fill});
}

UNIT_TEST_F(DrawList, IgnoresRectanglesWithNonPositiveDimensions)
{
    list_.draw(fungl::Rectangle{.size = {0, 10}});
    list_.draw(fungl::Rectangle{.size = {10, -1}});
    EXPECT_TRUE(std::empty(list_.triangles()));
}

UNIT_TEST_F(DrawList, RecordsCustomShapesInOrderAndClearsForReuse)
{
    constexpr fungl::Color wallColor{1, 1, 1};
    constexpr fungl::Color roofColor{1, 0, 0};
    const fungl::Triangle roof{fungl::Point{0, 10}, fungl::Point{10, 0}, fungl::Point{20, 10}, roofColor};
    list_.draw(test::House{.walls = {.position = {0, 10}, .size = {20, 30}, .color = wallColor}, .roof = roof});

    const auto triangles = list_.triangles();
    ASSERT_EQ(std::size(triangles), 3u);
    expectVertex(triangles[0][0], {0, 10, wallColor});
    expectVertex(triangles[1][0], {0, 10, wallColor});
    expectVertex(triangles[2][0], {0, 10, roofColor});
    expectVertex(triangles[2][1], {10, 0, roofColor});
    expectVertex(triangles[2][2], {20, 10, roofColor});

    list_.clear();
    EXPECT_TRUE(std::empty(list_.triangles()));
    list_.draw(roof);
    EXPECT_EQ(std::size(list_.triangles()), 1u);
}
