#include "Test.h"

import std;
import fungl;

#include "support/ExpectVertex.h"

namespace
{
    constexpr fungl::Color Border{.a = 0.25F};

    // Sum unsigned areas so overlapping triangles count twice, as they do when blending.
    auto Areas(const fungl::DrawList& list) -> std::pair<float, float>
    {
        float fill{};
        float border{};

        for (const auto& [a, b, c] : list.triangles())
        {
            const float area = 0.5F * std::abs(((b.x - a.x) * (c.y - a.y)) - ((b.y - a.y) * (c.x - a.x)));

            if (a.color.a == Border.a)
            {
                test::expectColor(a.color, Border);
                test::expectColor(b.color, Border);
                test::expectColor(c.color, Border);
                border += area;
            }
            else
            {
                fill += area;
            }
        }

        return {fill, border};
    }

    auto ExpectGradient(const fungl::Vertex& v) -> void
    {
        EXPECT_GE(v.x, 1);
        EXPECT_GE(v.y, 1);
        EXPECT_LE((4 * v.x) + (3 * v.y), 19);
        const float green = v.x / 6;
        const float blue = v.y / 8;
        const float alpha = 1 - (0.5F * green) - (0.25F * blue);
        test::expectColor(v.color, {.r = 1 - green - blue, .g = green, .b = blue, .a = alpha});
    }

    auto ExpectInset(const fungl::Vertex& v, const fungl::Rectangle& rectangle) -> void
    {
        const float inset = v.color.a == Border.a ? 0.0F : rectangle.outline.thickness;
        EXPECT_GE(v.x, inset);
        EXPECT_LE(v.x, rectangle.size.width - inset);
        EXPECT_GE(v.y, inset);
        EXPECT_LE(v.y, rectangle.size.height - inset);
    }
}

UNIT_TEST(Outline, PreservesTheTriangleGradientForBothWindings)
{
    constexpr fungl::Vertex a{.x = 0, .y = 0, .color = {.r = 1}};
    constexpr fungl::Vertex b{.x = 6, .y = 0, .color = {.g = 1, .a = 0.5F}};
    constexpr fungl::Vertex c{.x = 0, .y = 8, .color = {.b = 1, .a = 0.75F}};
    constexpr fungl::Outline outline{.color = Border, .thickness = 1};
    fungl::DrawList list;

    for (const auto& triangle : {fungl::Triangle{a, b, c, outline}, fungl::Triangle{a, c, b, outline}})
    {
        list.clear();
        list.draw(triangle);
        // The original inradius is two, so a one-unit inset leaves a quarter of the area.
        const auto [fill, border] = Areas(list);
        EXPECT_FLOAT_EQ(fill, 6);
        EXPECT_FLOAT_EQ(border, 18);

        for (const auto& face : list.triangles())
        {
            if (face.front().color.a != Border.a)
            {
                std::ranges::for_each(face, ExpectGradient);
            }
        }
    }
}

UNIT_TEST(Outline, InsetsFractionalRectangleBordersWithoutOverdraw)
{
    constexpr fungl::Rectangle rectangle{.size = {.width = 10, .height = 6}, .outline = {.color = Border, .thickness = 1.5F}};
    fungl::DrawList list;
    list.draw(rectangle);
    const auto [fill, border] = Areas(list);
    EXPECT_FLOAT_EQ(fill, 21);
    EXPECT_FLOAT_EQ(border, 39);

    for (const auto& vertex : list.triangles() | std::views::join)
    {
        ExpectInset(vertex, rectangle);
    }
}

UNIT_TEST(Outline, FillsTheShapeOnceWhenTheOutlineConsumesTheInterior)
{
    constexpr fungl::Triangle triangle{
        {.x = 0, .y = 0}, {.x = 6, .y = 0}, {.x = 0, .y = 8}, {.r = 1, .g = 1, .b = 1}, {.color = Border, .thickness = 2}};
    constexpr fungl::Rectangle rectangle{.size = {.width = 10, .height = 6}, .outline = {.color = Border, .thickness = 20}};
    fungl::DrawList list;
    list.draw(triangle);
    const auto [triangleFill, triangleBorder] = Areas(list);
    EXPECT_FLOAT_EQ(triangleFill, 0);
    EXPECT_FLOAT_EQ(triangleBorder, 24);
    list.clear();
    list.draw(rectangle);
    const auto [rectangleFill, rectangleBorder] = Areas(list);
    EXPECT_FLOAT_EQ(rectangleFill, 0);
    EXPECT_FLOAT_EQ(rectangleBorder, 60);
}

UNIT_TEST(Outline, InvalidThicknessLeavesTheOriginalFillUntouched)
{
    constexpr fungl::Color red{.r = 1};
    constexpr fungl::Point right{.x = 6, .y = 0};
    constexpr fungl::Point bottom{.x = 0, .y = 8};
    fungl::Triangle triangle{{.x = 0, .y = 0}, right, bottom, red};
    fungl::DrawList list;

    for (const float thickness : {0.0F, -1.0F, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
    {
        triangle.outline = {.color = Border, .thickness = thickness};
        list.clear();
        list.draw(triangle);
        ASSERT_EQ(std::size(list.triangles()), 1U);
        const auto& [a, b, c] = list.triangles().front();
        test::expectVertex(a, {.x = 0, .y = 0, .color = red});
        test::expectVertex(b, {.x = right.x, .y = 0, .color = red});
        test::expectVertex(c, {.x = 0, .y = bottom.y, .color = red});
    }
}
