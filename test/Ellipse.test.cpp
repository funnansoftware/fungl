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
    constexpr fungl::Ellipse ellipse{.center = {2, -4}, .radiusX = 20, .radiusY = 5};
    list_.draw(ellipse);
    const auto triangles = list_.triangles();
    ASSERT_GE(std::size(triangles), 4u);
    auto previous = triangles.back()[2];

    for (const auto& [center, a, b] : triangles)
    {
        test::expectVertex(center, {ellipse.center.x, ellipse.center.y});
        test::expectVertex(a, previous);
        const float x = (a.x - center.x) / ellipse.radiusX;
        const float y = (a.y - center.y) / ellipse.radiusY;
        EXPECT_NEAR(x * x + y * y, 1.0f, 1e-6f);
        EXPECT_GT((a.x - center.x) * (b.y - center.y) - (a.y - center.y) * (b.x - center.x), 0);
        previous = b;
    }
}

UNIT_TEST_F(Ellipse, IgnoresInvalidDimensionsAndCoordinates)
{
    list_.draw(fungl::Ellipse{.radiusX = 5, .radiusY = 0});
    list_.draw(fungl::Ellipse{.radiusX = -1, .radiusY = 5});
    list_.draw(fungl::Ellipse{.radiusX = 5, .radiusY = std::numeric_limits<float>::infinity()});
    list_.draw(fungl::Ellipse{.center = {std::numeric_limits<float>::quiet_NaN(), 0}, .radiusX = 5, .radiusY = 5});
    EXPECT_TRUE(std::empty(list_.triangles()));
}

UNIT_TEST_F(Ellipse, MeasuresThicknessPerpendicularToTheCurve)
{
    list_.draw(fungl::Ellipse{.radiusX = 16, .radiusY = 8, .outline = {.thickness = 2}});
    // At 45 degrees the outward normal is (1, 2) normalized.
    const float x = 8 * std::numbers::sqrt2_v<float> - 2 / std::sqrt(5.0f);
    const float y = 4 * std::numbers::sqrt2_v<float> - 4 / std::sqrt(5.0f);
    const auto matches = [=](const fungl::Vertex& v) { return std::abs(v.x - x) < 1e-5f && std::abs(v.y - y) < 1e-5f; };
    EXPECT_TRUE(std::ranges::any_of(list_.triangles() | std::views::join, matches));
}

UNIT_TEST_F(Ellipse, ThickOutlinesDoNotFoldOverAtTheTips)
{
    const auto area = [this]
    {
        float sum{};

        for (const auto& [a, b, c] : list_.triangles())
        {
            const float twiceArea = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
            EXPECT_GT(twiceArea, 0);
            sum += twiceArea * 0.5f;
        }

        return sum;
    };

    for (auto ellipse : {fungl::Ellipse{.radiusX = 10, .radiusY = 2}, fungl::Ellipse{.radiusX = 2, .radiusY = 10}})
    {
        list_.clear();
        list_.draw(ellipse);
        const float filledArea = area();
        list_.clear();
        ellipse.outline = {.color = {1, 0, 0, 0.5f}, .thickness = 1};
        list_.draw(ellipse);
        EXPECT_NEAR(area(), filledArea, 1e-4f);

        list_.clear();
        ellipse.outline.thickness = 2;
        list_.draw(ellipse);
        EXPECT_FLOAT_EQ(area(), filledArea);

        for (const auto& vertex : list_.triangles() | std::views::join)
        {
            test::expectColor(vertex.color, ellipse.outline.color);
        }
    }
}
