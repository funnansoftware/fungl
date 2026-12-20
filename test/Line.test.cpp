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
    constexpr fungl::Color color{0.25f, 0.5f, 1, 0.75f};
    list_.draw(fungl::Line{.start = {2, 4}, .end = {8, 12}, .thickness = 10, .color = color});

    const auto triangles = list_.triangles();
    ASSERT_EQ(std::size(triangles), 2u);
    test::expectVertex(triangles[0][0], {6, 1, color});
    test::expectVertex(triangles[0][1], {12, 9, color});
    test::expectVertex(triangles[0][2], {4, 15, color});
    test::expectVertex(triangles[1][0], {6, 1, color});
    test::expectVertex(triangles[1][1], {4, 15, color});
    test::expectVertex(triangles[1][2], {-2, 7, color});
}

UNIT_TEST_F(Line, DefaultsToOneUnitAndOpaqueWhite)
{
    list_.draw(fungl::Line{.start = {3, 2}, .end = {3, -1}});

    const auto triangles = list_.triangles();
    ASSERT_EQ(std::size(triangles), 2u);
    test::expectVertex(triangles[0][0], {2.5f, 2});
    test::expectVertex(triangles[0][2], {3.5f, -1});
}

UNIT_TEST_F(Line, IgnoresDegenerateAndNonFiniteGeometry)
{
    constexpr float infinity = std::numeric_limits<float>::infinity();
    list_.draw(fungl::Line{.start = {2, 3}, .end = {2, 3}});
    list_.draw(fungl::Line{.end = {2, 3}, .thickness = 0});
    list_.draw(fungl::Line{.end = {2, 3}, .thickness = -1});
    list_.draw(fungl::Line{.end = {2, 3}, .thickness = infinity});
    list_.draw(fungl::Line{.end = {infinity, 3}});
    EXPECT_TRUE(std::empty(list_.triangles()));
}
