#include "Test.h"

import std;
import fungl;

namespace
{
    class Rectangle : public ::testing::Test
    {
    protected:
        fungl::DrawList list_;
        fungl::Rectangle rectangle_{.position = {-12, -8}, .size = {24, 16}, .radius = 6};

        // Check winding and count overlapping triangles twice, just as alpha blending would.
        auto drawAreas() -> std::pair<float, float>
        {
            list_.clear();
            list_.draw(rectangle_);
            float fill{};
            float border{};

            for (const auto& [a, b, c] : list_.triangles())
            {
                const float area = 0.5f * ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x));
                EXPECT_GT(area, 0);

                if (a.color.a == rectangle_.color.a)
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
    };
}

UNIT_TEST_F(Rectangle, NonPositiveAndNonFiniteRadiiKeepSquareCorners)
{
    for (const float radius : {0.0f, -1.0f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
    {
        rectangle_.radius = radius;
        EXPECT_FLOAT_EQ(drawAreas().first, 24 * 16);
        EXPECT_EQ(std::size(list_.triangles()), 2u);
    }
}

UNIT_TEST_F(Rectangle, ClampsTheRadiusToHalfTheShorterSide)
{
    for (const auto size : {fungl::Size{19, 9}, fungl::Size{9, 19}, fungl::Size{9, 9}})
    {
        rectangle_.size = size;
        rectangle_.radius = 4.5f;
        const float area = drawAreas().first;
        EXPECT_GT(area, 0);
        EXPECT_LT(area, size.width * size.height);
        rectangle_.radius = 100;
        EXPECT_FLOAT_EQ(drawAreas().first, area);
    }
}

UNIT_TEST_F(Rectangle, InsetsArcsAroundTheSameFourCenters)
{
    const float area = drawAreas().first;
    rectangle_.outline = {.color = {1, 0, 0, 0.5f}, .thickness = 2};
    const auto [fill, border] = drawAreas();
    EXPECT_GT(fill, 0);
    EXPECT_GT(border, 0);
    EXPECT_NEAR(fill + border, area, 1e-4f);

    constexpr float tolerance = 1e-5f;

    // The four corner centers are at (+/-6, +/-2) for both contours.
    for (const auto& v : list_.triangles() | std::views::join)
    {
        const float dx = std::max(0.0f, std::abs(v.x) - 6);
        const float dy = std::max(0.0f, std::abs(v.y) - 2);
        const float distance = std::hypot(dx, dy);
        EXPECT_LE(distance, 6 + tolerance);

        if (v.color.a == rectangle_.color.a)
        {
            EXPECT_LE(distance, 4 + tolerance);
        }
        else
        {
            EXPECT_GE(distance, 4 - tolerance);
        }
    }
}

UNIT_TEST_F(Rectangle, ThickOutlineSquaresTheInteriorThenCoversIt)
{
    const float area = drawAreas().first;
    rectangle_.outline = {.color = {1, 0, 0, 0.5f}, .thickness = 7};
    const auto [fill, border] = drawAreas();
    EXPECT_FLOAT_EQ(fill, 10 * 2);
    EXPECT_NEAR(fill + border, area, 1e-4f);

    rectangle_.outline.thickness = 8;
    const auto [remaining, covered] = drawAreas();
    EXPECT_FLOAT_EQ(remaining, 0);
    EXPECT_NEAR(covered, area, 1e-4f);
}
