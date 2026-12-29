#include "Test.h"

import std;
import fungl;

namespace
{
    constexpr fungl::Rectangle Rounded{.position = {.x = -12, .y = -8}, .size = {.width = 24, .height = 16}, .radius = 6};
    constexpr fungl::Color Border{.r = 1, .a = 0.5F};

    // Check winding and count overlapping triangles twice, just as alpha blending would.
    auto DrawAreas(fungl::DrawList& list, const fungl::Rectangle& rectangle) -> std::pair<float, float>
    {
        list.clear();
        list.draw(rectangle);
        float fill{};
        float border{};

        for (const auto& [a, b, c] : list.triangles())
        {
            const float area = 0.5F * (((b.x - a.x) * (c.y - a.y)) - ((b.y - a.y) * (c.x - a.x)));
            EXPECT_GT(area, 0);

            if (a.color.a == rectangle.color.a)
            {
                fill += area;
            }
            else
            {
                border += area;
            }
        }

        return {fill, border};
    }

    auto ExpectCorner(const fungl::Vertex& vertex) -> void
    {
        constexpr float tolerance = 1e-5F;
        // The four corner centers are at (+/-6, +/-2) for both contours.
        const float dx = std::max(0.0F, std::abs(vertex.x) - 6);
        const float dy = std::max(0.0F, std::abs(vertex.y) - 2);
        const float distance = std::hypot(dx, dy);
        EXPECT_LE(distance, 6 + tolerance);

        if (vertex.color.a == Rounded.color.a)
        {
            EXPECT_LE(distance, 4 + tolerance);
        }
        else
        {
            EXPECT_GE(distance, 4 - tolerance);
        }
    }
}

UNIT_TEST(Rectangle, BoundsFollowTheOuterBoxRegardlessOfRadiusAndOutline)
{
    constexpr fungl::Point origin{.x = -12.5F, .y = -8.25F};
    auto rectangle = Rounded;
    rectangle.position = origin;
    rectangle.outline = {.color = Border, .thickness = 2};
    EXPECT_EQ(rectangle.bounds(), (fungl::Bounds{.left = -12.5F, .top = -8.25F, .right = 11.5F, .bottom = 7.75F}));
    EXPECT_TRUE(rectangle.bounds().contains(rectangle.position));

    rectangle.size.width = 0;
    EXPECT_TRUE(rectangle.bounds().empty());
    rectangle.size = {.width = Rounded.size.width, .height = -1};
    EXPECT_TRUE(rectangle.bounds().empty());
}

UNIT_TEST(Rectangle, NonPositiveAndNonFiniteRadiiKeepSquareCorners)
{
    fungl::DrawList list;
    auto rectangle = Rounded;

    for (const float radius : {0.0F, -1.0F, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
    {
        rectangle.radius = radius;
        EXPECT_FLOAT_EQ(DrawAreas(list, rectangle).first, 24 * 16);
        EXPECT_EQ(std::size(list.triangles()), 2U);
    }
}

UNIT_TEST(Rectangle, ClampsTheRadiusToHalfTheShorterSide)
{
    constexpr float oversizedRadius = 100;
    fungl::DrawList list;
    auto rectangle = Rounded;

    for (const auto size : {fungl::Size{.width = 19, .height = 9}, fungl::Size{.width = 9, .height = 19}, fungl::Size{.width = 9, .height = 9}})
    {
        rectangle.size = size;
        rectangle.radius = static_cast<float>(std::min(size.width, size.height)) / 2;
        const float area = DrawAreas(list, rectangle).first;
        EXPECT_GT(area, 0);
        EXPECT_LT(area, size.width * size.height);
        rectangle.radius = oversizedRadius;
        EXPECT_FLOAT_EQ(DrawAreas(list, rectangle).first, area);
    }
}

UNIT_TEST(Rectangle, InsetsArcsAroundTheSameFourCenters)
{
    fungl::DrawList list;
    const float area = DrawAreas(list, Rounded).first;
    auto rectangle = Rounded;
    rectangle.outline = {.color = Border, .thickness = 2};
    const auto [fill, border] = DrawAreas(list, rectangle);
    EXPECT_GT(fill, 0);
    EXPECT_GT(border, 0);
    EXPECT_NEAR(fill + border, area, 1e-4F);
    std::ranges::for_each(list.triangles() | std::views::join, ExpectCorner);
}

UNIT_TEST(Rectangle, ThickOutlineSquaresTheInteriorThenCoversIt)
{
    fungl::DrawList list;
    const float area = DrawAreas(list, Rounded).first;
    constexpr float halfHeight = Rounded.size.height / 2.0F;
    auto rectangle = Rounded;
    rectangle.outline = {.color = Border, .thickness = halfHeight - 1};
    const auto [fill, border] = DrawAreas(list, rectangle);
    EXPECT_FLOAT_EQ(fill, 10 * 2);
    EXPECT_NEAR(fill + border, area, 1e-4F);

    rectangle.outline.thickness = halfHeight;
    const auto [remaining, covered] = DrawAreas(list, rectangle);
    EXPECT_FLOAT_EQ(remaining, 0);
    EXPECT_NEAR(covered, area, 1e-4F);
}
