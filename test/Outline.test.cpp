#include "Test.h"

import std;
import fungl;

#include "support/ExpectVertex.h"

namespace
{
    class Outline : public ::testing::Test
    {
    protected:
        static constexpr fungl::Color border{0, 0, 0, 0.25f};
        fungl::DrawList list_;

        // Sum unsigned areas so overlapping triangles count twice, as they do when blending.
        auto expectAreas(float expectedFill, float expectedBorder) const -> void
        {
            float fillArea{};
            float borderArea{};

            for (const auto& [a, b, c] : list_.triangles())
            {
                const float area = 0.5f * std::abs((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x));

                if (a.color.a == border.a)
                {
                    test::expectColor(a.color, border);
                    test::expectColor(b.color, border);
                    test::expectColor(c.color, border);
                    borderArea += area;
                }
                else
                {
                    fillArea += area;
                }
            }

            EXPECT_FLOAT_EQ(fillArea, expectedFill);
            EXPECT_FLOAT_EQ(borderArea, expectedBorder);
        }
    };
}

UNIT_TEST_F(Outline, PreservesTheTriangleGradientForBothWindings)
{
    constexpr fungl::Vertex a{0, 0, {1, 0, 0}};
    constexpr fungl::Vertex b{6, 0, {0, 1, 0, 0.5f}};
    constexpr fungl::Vertex c{0, 8, {0, 0, 1, 0.75f}};
    constexpr fungl::Outline outline{.color = border, .thickness = 1};

    for (const auto& triangle : {fungl::Triangle{a, b, c, outline}, fungl::Triangle{a, c, b, outline}})
    {
        list_.clear();
        list_.draw(triangle);
        // The original inradius is two, so a one-unit inset leaves a quarter of the area.
        expectAreas(6, 18);

        for (const auto& face : list_.triangles())
        {
            if (face[0].color.a == border.a)
            {
                continue;
            }

            for (const auto& v : face)
            {
                EXPECT_GE(v.x, 1);
                EXPECT_GE(v.y, 1);
                EXPECT_LE(4 * v.x + 3 * v.y, 19);
                const float green = v.x / 6;
                const float blue = v.y / 8;
                test::expectColor(v.color, {1 - green - blue, green, blue, 1 - 0.5f * green - 0.25f * blue});
            }
        }
    }
}

UNIT_TEST_F(Outline, InsetsFractionalRectangleBordersWithoutOverdraw)
{
    list_.draw(fungl::Rectangle{.size = {10, 6}, .outline = {.color = border, .thickness = 1.5f}});
    expectAreas(21, 39);

    for (const auto& face : list_.triangles())
    {
        for (const auto& v : face)
        {
            const float inset = v.color.a == border.a ? 0.0f : 1.5f;
            EXPECT_GE(v.x, inset);
            EXPECT_LE(v.x, 10 - inset);
            EXPECT_GE(v.y, inset);
            EXPECT_LE(v.y, 6 - inset);
        }
    }
}

UNIT_TEST_F(Outline, FillsTheShapeOnceWhenTheOutlineConsumesTheInterior)
{
    list_.draw(fungl::Triangle{{0, 0}, {6, 0}, {0, 8}, {1, 1, 1}, {.color = border, .thickness = 2}});
    expectAreas(0, 24);
    list_.clear();
    list_.draw(fungl::Rectangle{.size = {10, 6}, .outline = {.color = border, .thickness = 20}});
    expectAreas(0, 60);
}

UNIT_TEST_F(Outline, InvalidThicknessLeavesTheOriginalFillUntouched)
{
    fungl::Triangle triangle{{0, 0}, {6, 0}, {0, 8}, {1, 0, 0}};

    for (const float thickness : {0.0f, -1.0f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
    {
        triangle.outline = {.color = border, .thickness = thickness};
        list_.clear();
        list_.draw(triangle);
        ASSERT_EQ(std::size(list_.triangles()), 1u);
        test::expectVertex(list_.triangles()[0][0], {0, 0, {1, 0, 0}});
        test::expectVertex(list_.triangles()[0][1], {6, 0, {1, 0, 0}});
        test::expectVertex(list_.triangles()[0][2], {0, 8, {1, 0, 0}});
    }
}
