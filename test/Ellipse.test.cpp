#include "Test.h"

import std;
import fungl;

#include "support/ExpectVertex.h"

namespace
{
    static_assert(fungl::Drawable<fungl::Ellipse>);

    class Ellipse : public ::testing::Test
    {
    protected:
        fungl::DrawList list_;
    };
}

UNIT_TEST_F(Ellipse, FillsAClosedCurveWithIndependentRadii)
{
    constexpr fungl::Ellipse ellipse{.center = {.x = 2, .y = -4}, .radiusX = 20, .radiusY = 5};
    list_.draw(ellipse);
    const auto triangles = list_.triangles();
    ASSERT_GE(std::size(triangles), 4U);
    auto previous = triangles.back().back();

    for (const auto& [center, a, b] : triangles)
    {
        test::ExpectVertex(center, {.x = ellipse.center.x, .y = ellipse.center.y});
        test::ExpectVertex(a, previous);
        const float x = (a.x - center.x) / ellipse.radiusX;
        const float y = (a.y - center.y) / ellipse.radiusY;
        EXPECT_NEAR((x * x) + (y * y), 1.0F, 1e-6F);
        EXPECT_GT(((a.x - center.x) * (b.y - center.y)) - ((a.y - center.y) * (b.x - center.x)), 0);
        previous = b;
    }
}

UNIT_TEST_F(Ellipse, SmoothFillAndOutlineShareOneQuadAtTheOuterBounds)
{
    constexpr fungl::Ellipse ellipse{
        .center = {.x = 2.25F, .y = -4}, .radiusX = 20, .radiusY = 5.5F, .outline = {.thickness = 0.5F}, .edges = fungl::EdgeMode::Smooth};
    list_.draw(ellipse);
    ASSERT_EQ(std::size(list_.triangles()), 2U);

    for (const auto& vertex : list_.triangles() | std::views::join)
    {
        EXPECT_FLOAT_EQ(std::abs(vertex.x - ellipse.center.x), ellipse.radiusX);
        EXPECT_FLOAT_EQ(std::abs(vertex.y - ellipse.center.y), ellipse.radiusY);
    }
}

UNIT_TEST_F(Ellipse, IgnoresInvalidDimensionsAndCoordinates)
{
    constexpr float validRadius = 5;
    list_.draw(fungl::Ellipse{.radiusX = validRadius, .radiusY = 0});
    list_.draw(fungl::Ellipse{.radiusX = -1, .radiusY = validRadius});
    list_.draw(fungl::Ellipse{.radiusX = validRadius, .radiusY = std::numeric_limits<float>::infinity()});
    list_.draw(fungl::Ellipse{.radiusX = validRadius, .radiusY = 0, .edges = fungl::EdgeMode::Smooth});
    list_.draw(fungl::Ellipse{.center = {.x = std::numeric_limits<float>::quiet_NaN(), .y = 0}, .radiusX = validRadius, .radiusY = validRadius});
    EXPECT_TRUE(std::empty(list_.triangles()));
}

UNIT_TEST_F(Ellipse, MeasuresThicknessPerpendicularToTheCurve)
{
    constexpr fungl::Ellipse ellipse{.radiusX = 16, .radiusY = 8, .outline = {.thickness = 2}};
    list_.draw(ellipse);

    // At 45 degrees the outward normal is (1, 2) normalized.
    constexpr float diagonal = std::numbers::sqrt2_v<float> / 2;
    const float inset = ellipse.outline.thickness / std::sqrt(5.0F);
    const float x = (ellipse.radiusX * diagonal) - inset;
    const float y = (ellipse.radiusY * diagonal) - (2 * inset);
    constexpr float tolerance = 1e-5F;
    const auto matches = [=](const fungl::Vertex& v) { return std::abs(v.x - x) < tolerance && std::abs(v.y - y) < tolerance; };
    EXPECT_TRUE(std::ranges::any_of(list_.triangles() | std::views::join, matches));
}

UNIT_TEST_F(Ellipse, ThickOutlinesDoNotFoldOverAtTheTips)
{
    const auto area = [this]
    {
        float sum{};

        for (const auto& [a, b, c] : list_.triangles())
        {
            const float twiceArea = ((b.x - a.x) * (c.y - a.y)) - ((b.y - a.y) * (c.x - a.x));
            EXPECT_GT(twiceArea, 0);
            sum += twiceArea / 2;
        }

        return sum;
    };

    constexpr fungl::Outline outline{.color = {.r = 1, .a = 0.5F}, .thickness = 1};

    for (auto ellipse : {fungl::Ellipse{.radiusX = 10, .radiusY = 2}, fungl::Ellipse{.radiusX = 2, .radiusY = 10}})
    {
        list_.clear();
        list_.draw(ellipse);
        const float filledArea = area();
        list_.clear();
        ellipse.outline = outline;
        list_.draw(ellipse);
        EXPECT_NEAR(area(), filledArea, 1e-4F);

        list_.clear();
        ellipse.outline.thickness = 2;
        list_.draw(ellipse);
        EXPECT_FLOAT_EQ(area(), filledArea);

        for (const auto& vertex : list_.triangles() | std::views::join)
        {
            test::ExpectColor(vertex.color, ellipse.outline.color);
        }
    }
}
