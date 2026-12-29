#include "Test.h"

import std;
import fungl;

namespace
{
    using fungl::Point;

    constexpr Point Start{.x = 3, .y = -4};
    constexpr Point End{.x = -5, .y = 2};
    constexpr Point Displacement{.x = -8, .y = 6};
    constexpr Point Doubled{.x = 6, .y = -8};

    static_assert(std::is_aggregate_v<Point>);
    static_assert(Point{} == Point{.x = 0, .y = 0});
    static_assert(Start + End == Point{.x = -2, .y = -2});
    static_assert(End - Start == Displacement);
    static_assert(-Start == Point{.x = -3, .y = 4});
    static_assert(Start * 2 == Doubled);
    static_assert(2 * Start == Doubled);
    static_assert(Doubled / 2 == Start);
}

UNIT_TEST(Point, CompoundAssignmentsReturnTheModifiedPoint)
{
    auto point = Start;
    EXPECT_EQ(&(point += End), &point);
    EXPECT_EQ(point, Start + End);
    EXPECT_EQ(&(point -= End), &point);
    EXPECT_EQ(point, Start);
    EXPECT_EQ(&(point *= 2), &point);
    EXPECT_EQ(point, Doubled);
    EXPECT_EQ(&(point /= 2), &point);
    EXPECT_EQ(point, Start);
}

UNIT_TEST(Point, MeasuresProductsLengthsAndDistances)
{
    constexpr auto dot = fungl::Dot(Start, End);
    constexpr auto cross = fungl::Cross(Start, End);
    constexpr auto squaredLength = fungl::LengthSquared(Start);
    constexpr auto squaredDistance = fungl::DistanceSquared(Start, End);
    EXPECT_FLOAT_EQ(dot, -23);
    EXPECT_FLOAT_EQ(cross, -14);
    EXPECT_FLOAT_EQ(fungl::Cross(End, Start), -cross);
    EXPECT_FLOAT_EQ(squaredLength, 25);
    EXPECT_FLOAT_EQ(squaredDistance, 100);
    EXPECT_FLOAT_EQ(fungl::Length(Start), 5);
    EXPECT_FLOAT_EQ(fungl::Distance(Start, End), 10);
    EXPECT_FLOAT_EQ(fungl::Distance(Start, Start), 0);
}

UNIT_TEST(Point, NormalizesZeroAndPreservesDirectionAcrossFiniteScales)
{
    EXPECT_EQ(fungl::Normalize({}), Point{});
    constexpr float diagonal = std::numbers::sqrt2_v<float> / 2;

    for (const float scale : {std::numeric_limits<float>::min(), 1.0F, std::numeric_limits<float>::max()})
    {
        const auto direction = fungl::Normalize({.x = scale, .y = -scale});
        EXPECT_FLOAT_EQ(direction.x, diagonal);
        EXPECT_FLOAT_EQ(direction.y, -diagonal);
    }
}

UNIT_TEST(Point, PreservesPartialInputAndTreatsNonpositiveLimitsAsZero)
{
    constexpr Point partial{.x = 0.5F, .y = -0.25F};
    EXPECT_EQ(fungl::ClampLength(partial, 1), partial);
    EXPECT_EQ(fungl::ClampLength(Start, 5), Start);
    EXPECT_EQ(fungl::ClampLength({}, 1), Point{});
    EXPECT_EQ(fungl::ClampLength(Start, 0), Point{});
    EXPECT_EQ(fungl::ClampLength(Start, -1), Point{});
}

UNIT_TEST(Point, LimitsDiagonalMovementAcrossFiniteScales)
{
    // Scale both the 3-4-5 triangle and its limit so even the smallest result is normal.
    for (const float scale : {std::numeric_limits<float>::min(), 1.0F, std::numeric_limits<float>::max() / 4})
    {
        const auto move = fungl::ClampLength(Start * scale, 2 * scale);
        EXPECT_FLOAT_EQ(move.x, 1.2F * scale);
        EXPECT_FLOAT_EQ(move.y, -1.6F * scale);
    }
}

UNIT_TEST(Point, InterpolatesBothCoordinatesAndExtrapolatesPastTheEnd)
{
    static_assert(fungl::Lerp(Start, End, 0) == Start);
    static_assert(fungl::Lerp(Start, End, 1) == End);
    constexpr auto middle = fungl::Lerp(Start, End, 0.5F);
    EXPECT_EQ(middle, (Point{.x = -1, .y = -1}));
    EXPECT_EQ(fungl::Lerp(Start, End, 2), (Point{.x = -13, .y = 8}));
}
