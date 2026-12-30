#include "Test.h"

import std;
import fungl;

#include "support/ExpectVertex.h"

namespace
{
    static_assert(fungl::Drawable<fungl::Line>);

    class Line : public ::testing::Test
    {
    protected:
        fungl::DrawList list_;
    };
}

UNIT_TEST_F(Line, CentersThicknessOnADiagonalWithFlatEnds)
{
    constexpr fungl::Color color{.r = 0.25F, .g = 0.5F, .b = 1, .a = 0.75F};
    constexpr fungl::Line diagonal{.start = {.x = 2, .y = 4}, .end = {.x = 8, .y = 12}, .thickness = 10, .color = color};
    list_.draw(diagonal);

    constexpr fungl::Vertex startLeft{.x = 6, .y = 1, .color = color};
    constexpr fungl::Vertex endLeft{.x = 12, .y = 9, .color = color};
    constexpr fungl::Vertex endRight{.x = 4, .y = 15, .color = color};
    constexpr fungl::Vertex startRight{.x = -2, .y = 7, .color = color};
    const auto triangles = list_.triangles();
    ASSERT_EQ(std::size(triangles), 2U);
    const auto& [a, b, c] = triangles.front();
    const auto& [d, e, f] = triangles.back();
    test::ExpectVertex(a, startLeft);
    test::ExpectVertex(b, endLeft);
    test::ExpectVertex(c, endRight);
    test::ExpectVertex(d, startLeft);
    test::ExpectVertex(e, endRight);
    test::ExpectVertex(f, startRight);
}

UNIT_TEST_F(Line, DefaultsToOneUnitAndOpaqueWhite)
{
    constexpr fungl::Line line{.start = {.x = 3, .y = 2}, .end = {.x = 3, .y = -1}};
    EXPECT_EQ(line.cap, fungl::LineCap::Flat);
    EXPECT_EQ(line.units, fungl::StrokeUnits::Local);
    EXPECT_FALSE(line.edges);
    list_.draw(line);

    const auto triangles = list_.triangles();
    ASSERT_EQ(std::size(triangles), 2U);
    constexpr fungl::Vertex start{.x = 2.5F, .y = 2};
    constexpr fungl::Vertex end{.x = 3.5F, .y = -1};
    test::ExpectVertex(triangles.front().front(), start);
    test::ExpectVertex(triangles.front().back(), end);
}

UNIT_TEST_F(Line, ExtendsTheLocalQuadByHalfTheWidthForSquareAndRoundCaps)
{
    constexpr fungl::Line line{.start = {.x = 2, .y = 4}, .end = {.x = 8, .y = 4}, .thickness = 4, .edges = fungl::EdgeMode::Smooth};

    for (const auto cap : {fungl::LineCap::Square, fungl::LineCap::Round})
    {
        auto extended = line;
        extended.cap = cap;
        list_.clear();
        list_.draw(extended);
        const auto triangles = list_.triangles();
        ASSERT_EQ(std::size(triangles), 2U);
        const auto& a = triangles.front().front();
        const auto& c = triangles.front().back();
        constexpr fungl::Point topLeft{.x = 0, .y = 2};
        constexpr fungl::Point bottomRight{.x = 10, .y = 6};
        EXPECT_EQ((fungl::Point{.x = a.x, .y = a.y}), topLeft);
        EXPECT_EQ((fungl::Point{.x = c.x, .y = c.y}), bottomRight);
    }
}

UNIT_TEST_F(Line, IgnoresDegenerateAndNonFiniteGeometry)
{
    constexpr float infinity = std::numeric_limits<float>::infinity();
    list_.draw(fungl::Line{.start = {.x = 2, .y = 3}, .end = {.x = 2, .y = 3}});
    list_.draw(fungl::Line{.end = {.x = 2, .y = 3}, .thickness = 0});
    list_.draw(fungl::Line{.end = {.x = 2, .y = 3}, .thickness = -1});
    list_.draw(fungl::Line{.end = {.x = 2, .y = 3}, .thickness = infinity});
    list_.draw(fungl::Line{.end = {.x = infinity, .y = 3}});
    EXPECT_TRUE(std::empty(list_.triangles()));
}
