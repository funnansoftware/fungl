#include "Test.h"

import std;
import fungl;

#include "support/ExpectVertex.h"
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

    using test::ExpectVertex;

    class DrawList : public ::testing::Test
    {
    protected:
        fungl::DrawList list_;
    };
}

UNIT_TEST_F(DrawList, PreservesVertexOrderAndColors)
{
    constexpr fungl::Vertex top{.x = 20, .y = 0, .color = {.r = 1, .g = 0, .b = 0}};
    constexpr fungl::Vertex left{.x = 0, .y = 40, .color = {.r = 0, .g = 0, .b = 1}};
    constexpr fungl::Vertex right{.x = 40, .y = 40, .color = {.r = 0, .g = 1, .b = 0}};
    list_.draw(fungl::Triangle{top, left, right});

    const auto triangles = list_.triangles();
    ASSERT_EQ(std::size(triangles), 1U);
    const auto& [first, second, third] = triangles.front();
    ExpectVertex(first, top);
    ExpectVertex(second, left);
    ExpectVertex(third, right);
}

UNIT_TEST_F(DrawList, CapturesRectangleGeometryAndFillAtDrawTime)
{
    constexpr fungl::Color fill{.r = 0.25F, .g = 0.5F, .b = 1, .a = 0.75F};
    constexpr fungl::Vertex topLeft{.x = -2.5F, .y = 3, .color = fill};
    constexpr fungl::Vertex topRight{.x = 7.5F, .y = 3, .color = fill};
    constexpr fungl::Vertex bottomRight{.x = 7.5F, .y = 8, .color = fill};
    constexpr fungl::Vertex bottomLeft{.x = -2.5F, .y = 8, .color = fill};
    constexpr fungl::Size size{.width = 10, .height = 5};
    fungl::Rectangle rectangle{.position = {.x = topLeft.x, .y = topLeft.y}, .size = size, .color = fill};
    list_.draw(rectangle);
    rectangle.position = {};
    rectangle.color = {};

    const auto triangles = list_.triangles();
    ASSERT_EQ(std::size(triangles), 2U);
    const auto& [a, b, c] = triangles.front();
    const auto& [d, e, f] = triangles.back();
    ExpectVertex(a, topLeft);
    ExpectVertex(b, topRight);
    ExpectVertex(c, bottomRight);
    ExpectVertex(d, topLeft);
    ExpectVertex(e, bottomRight);
    ExpectVertex(f, bottomLeft);
}

UNIT_TEST_F(DrawList, IgnoresRectanglesWithNonPositiveDimensions)
{
    constexpr int validSide = 10;
    list_.draw(fungl::Rectangle{.size = {.width = 0, .height = validSide}});
    list_.draw(fungl::Rectangle{.size = {.width = validSide, .height = -1}});
    EXPECT_TRUE(std::empty(list_.triangles()));
}

UNIT_TEST_F(DrawList, PreservesTheFirstTextErrorUntilCleared)
{
    fungl::Text label;
    label.text.assign("A\0B", 3);
    list_.draw(label);
    const auto first = list_.status();
    ASSERT_FALSE(first);
    EXPECT_EQ(first.error().code, fungl::ErrorCode::TextRenderingFailed);
    EXPECT_FALSE(std::empty(first.error().message));

    label.text = "A";
    label.scale = 0;
    list_.draw(label);
    label.scale = 1;
    list_.draw(label);
    const auto status = list_.status();
    ASSERT_FALSE(status);
    EXPECT_EQ(status.error().message, first.error().message);

    list_.clear();
    EXPECT_TRUE(list_.status());
    list_.draw(label);
    EXPECT_TRUE(list_.status());
    EXPECT_FALSE(std::empty(list_.triangles()));
}

UNIT_TEST_F(DrawList, RecordsCustomShapesInOrderAndClearsForReuse)
{
    constexpr fungl::Color wallColor{.r = 1, .g = 1, .b = 1};
    constexpr fungl::Color roofColor{.r = 1, .g = 0, .b = 0};
    constexpr fungl::Point left{.x = 0, .y = 10};
    constexpr fungl::Point peak{.x = 10, .y = 0};
    constexpr fungl::Point right{.x = 20, .y = 10};
    constexpr fungl::Triangle roof{left, peak, right, roofColor};
    constexpr fungl::Rectangle walls{.position = left, .size = {.width = 20, .height = 30}, .color = wallColor};
    list_.draw(test::House{.walls = walls, .roof = roof});

    const auto triangles = list_.triangles();
    ASSERT_EQ(std::size(triangles), 3U);
    constexpr fungl::Vertex wallCorner{.x = left.x, .y = left.y, .color = wallColor};

    for (const auto& wall : triangles.first<2>())
    {
        ExpectVertex(wall.front(), wallCorner);
    }

    const auto& [a, b, c] = triangles.back();
    ExpectVertex(a, {.x = left.x, .y = left.y, .color = roofColor});
    ExpectVertex(b, {.x = peak.x, .y = peak.y, .color = roofColor});
    ExpectVertex(c, {.x = right.x, .y = right.y, .color = roofColor});

    list_.clear();
    EXPECT_TRUE(std::empty(list_.triangles()));
    list_.draw(roof);
    EXPECT_EQ(std::size(list_.triangles()), 1U);
}
