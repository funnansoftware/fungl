#include "Test.h"

import std;
import fungl;

#include "support/ExpectVertex.h"

namespace
{
    static_assert(fungl::Drawable<fungl::Arc>);

    class Arc : public ::testing::Test
    {
    protected:
        fungl::DrawList list_;
    };
}

UNIT_TEST_F(Arc, UsesLineDefaultsAndCentersTheStrokeOnTheRadius)
{
    constexpr fungl::Arc ring{.center = {.x = 2, .y = -3}, .radius = 10, .sweepAngle = 360};
    constexpr float outerRadius = ring.radius + 0.5F;
    EXPECT_EQ(ring.cap, fungl::LineCap::Flat);
    EXPECT_EQ(ring.units, fungl::StrokeUnits::Local);
    EXPECT_FALSE(ring.edges);
    list_.draw(ring);

    const auto triangles = list_.triangles();
    ASSERT_EQ(std::size(triangles), 2U);
    test::ExpectVertex(triangles.front().front(), {.x = ring.center.x - outerRadius, .y = ring.center.y - outerRadius});
    EXPECT_FLOAT_EQ(triangles.front().back().x, ring.center.x + outerRadius);
    EXPECT_FLOAT_EQ(triangles.front().back().y, ring.center.y + outerRadius);
}

UNIT_TEST_F(Arc, RecordsOneQuadForSignedSweepsAndMultipleTurns)
{
    constexpr fungl::Arc stroke{.radius = 24,
                                .startAngle = 350,
                                .thickness = 0.5F,
                                .cap = fungl::LineCap::Round,
                                .units = fungl::StrokeUnits::Pixels,
                                .edges = fungl::EdgeMode::Smooth};

    for (const float sweep : {-720.0F, -270.0F, -0.5F, 0.5F, 90.0F, 450.0F})
    {
        SCOPED_TRACE(sweep);
        auto arc = stroke;
        arc.sweepAngle = sweep;
        list_.clear();
        list_.draw(arc);
        EXPECT_EQ(std::size(list_.triangles()), 2U);
    }
}

UNIT_TEST_F(Arc, IgnoresDegenerateAndNonFiniteGeometry)
{
    constexpr float validRadius = 10;
    constexpr float quarterTurn = 90;
    constexpr float infinity = std::numeric_limits<float>::infinity();
    constexpr float quietNaN = std::numeric_limits<float>::quiet_NaN();
    list_.draw(fungl::Arc{.radius = validRadius, .sweepAngle = 0, .cap = fungl::LineCap::Round});
    list_.draw(fungl::Arc{.radius = validRadius, .startAngle = infinity, .sweepAngle = quarterTurn});
    list_.draw(fungl::Arc{.radius = validRadius, .sweepAngle = quietNaN});
    list_.draw(fungl::Arc{.center = {.x = infinity, .y = 0}, .radius = validRadius, .sweepAngle = quarterTurn});

    for (const float invalid : {0.0F, -1.0F, infinity, quietNaN})
    {
        list_.draw(fungl::Arc{.radius = invalid, .sweepAngle = quarterTurn});
        list_.draw(fungl::Arc{.radius = validRadius, .sweepAngle = quarterTurn, .thickness = invalid});
    }

    EXPECT_TRUE(std::empty(list_.triangles()));
}
