#include "Test.h"

import std;
import fungl;
import fungl.vector;

namespace
{
    namespace fv = fungl::vector;

    static_assert(fungl::Drawable<fv::Stroke>);
    static_assert(std::copyable<fv::Stroke>);

    constexpr fungl::Point Start{.x = -2, .y = 1};
    constexpr fungl::Point Corner{.x = 8, .y = 1};
    constexpr fungl::Point End{.x = 8, .y = 7};

    auto ExpectInvalid(const fv::Path& path, const fv::StrokeStyle& style = {}) -> void
    {
        const auto result = fv::Stroke::create(path, style);
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, fungl::ErrorCode::InvalidStroke);
        EXPECT_FALSE(std::empty(result.error().message));
    }

    auto ExpectSameGeometry(const fv::Stroke& stroke, const fv::Path& pieces) -> void
    {
        const auto reference = fv::Stroke::create(pieces);
        ASSERT_TRUE(reference) << reference.error().message;
        fungl::DrawList actual;
        fungl::DrawList expected;
        actual.draw(stroke);
        expected.draw(*reference);
        ASSERT_EQ(std::size(actual.triangles()), std::size(expected.triangles()));
        constexpr float tolerance = 1e-5F;

        for (auto&& [a, b] : std::views::zip(actual.triangles() | std::views::join, expected.triangles() | std::views::join))
        {
            EXPECT_NEAR(a.x, b.x, tolerance);
            EXPECT_NEAR(a.y, b.y, tolerance);
        }
    }
}

UNIT_TEST(Stroke, DefaultsToLocalWhiteWithFlatCapsMiterJoinsAndInheritedEdges)
{
    constexpr fv::StrokeStyle style;
    constexpr fungl::Line line;
    EXPECT_EQ(style.thickness, line.thickness);
    EXPECT_EQ(style.color, line.color);
    EXPECT_EQ(style.cap, line.cap);
    EXPECT_EQ(style.units, line.units);
    EXPECT_EQ(style.edges, line.edges);
    EXPECT_EQ(style.join, fv::LineJoin::Miter);
    EXPECT_EQ(style.miterLimit, 4.0F);
    EXPECT_TRUE(std::empty(style.dashes.lengths()));
    EXPECT_EQ(style.dashOffset, 0);
}

UNIT_TEST(Stroke, RepeatsOddDashPatternsTwiceAndWrapsSignedOffsets)
{
    fv::Path path;
    path.moveTo(Start).lineTo(Corner);
    // Alternating 3, 2, 1 gives a period of 12. Start one unit into the first dash.
    fv::Path pieces;
    pieces.moveTo(Start).lineTo({.x = 0, .y = 1});
    pieces.moveTo({.x = 2, .y = 1}).lineTo({.x = 3, .y = 1});
    pieces.moveTo({.x = Corner.x - 2, .y = 1}).lineTo(Corner);
    constexpr std::array offsets{1.0F, -11.0F, 13.0F};

    for (const auto offset : offsets)
    {
        SCOPED_TRACE(offset);
        const auto stroke = fv::Stroke::create(path, {.dashes = {3, 2, 1}, .dashOffset = offset});
        ASSERT_TRUE(stroke) << stroke.error().message;
        ExpectSameGeometry(*stroke, pieces);
    }
}

UNIT_TEST(Stroke, CarriesDashPhaseAcrossSegmentsAndRestartsOnMoveTo)
{
    fv::Path path;
    path.moveTo(Start).lineTo(Corner).lineTo(End);
    path.moveTo(End).lineTo({.x = 2, .y = End.y});
    std::array<float, 2> lengths{4, 2};
    fv::StrokeStyle style{.dashes = fv::DashPattern{lengths}};
    lengths.fill(0);
    const auto stroke = fv::Stroke::create(path, style);
    ASSERT_TRUE(stroke) << stroke.error().message;
    auto copy = *stroke;
    style.dashes = {};
    copy.color = {.r = 1};
    EXPECT_EQ(stroke->color, style.color);

    // The second dash ends exactly at the corner. The next segment starts in a gap.
    fv::Path pieces;
    pieces.moveTo(Start).lineTo({.x = 2, .y = Start.y});
    pieces.moveTo({.x = 4, .y = Start.y}).lineTo(Corner);
    pieces.moveTo({.x = End.x, .y = 3}).lineTo(End);
    pieces.moveTo(End).lineTo({.x = 4, .y = End.y});
    ExpectSameGeometry(copy, pieces);
}

UNIT_TEST(Stroke, KeepsTheClosingGapWhenTheLastDashRoundsToAPoint)
{
    constexpr fungl::Point a{.x = 1000, .y = 1000};
    constexpr fungl::Point b{.x = 1010, .y = 1000};
    constexpr fungl::Point c{.x = 1010, .y = 1010};
    constexpr fungl::Point d{.x = 1000, .y = 1010};
    fv::Path path;
    path.moveTo(a).lineTo(b).lineTo(c).lineTo(d).close();
    constexpr float dash = 5;
    const auto stroke = fv::Stroke::create(path, {.dashes = {dash, std::nextafter(dash, 0.0F)}});
    ASSERT_TRUE(stroke);
    fv::Path pieces;
    constexpr float midpoint = 0.5F;

    for (const auto& [start, end] : std::array{std::pair{a, b}, std::pair{b, c}, std::pair{c, d}, std::pair{d, a}})
    {
        pieces.moveTo(start).lineTo(fungl::Lerp(start, end, midpoint));
    }

    ExpectSameGeometry(*stroke, pieces);
}

UNIT_TEST(Stroke, PreservesASmallNegativeOffsetAcrossALongGap)
{
    fv::Path path;
    path.moveTo(Start).lineTo(Corner);
    constexpr float gap = 1e20F;
    const auto stroke = fv::Stroke::create(path, {.dashes = {2, gap}, .dashOffset = -1});
    ASSERT_TRUE(stroke);
    fv::Path pieces;
    pieces.moveTo({.x = -1, .y = 1}).lineTo({.x = 1, .y = 1});
    ExpectSameGeometry(*stroke, pieces);
}

UNIT_TEST(Stroke, AcceptsAValidContourEntirelyInsideAGap)
{
    const fv::StrokeStyle style{.dashes = {2, 10}, .dashOffset = 2};
    fv::Path path;
    ExpectInvalid(path.moveTo(Start), style);
    const auto stroke = fv::Stroke::create(path.lineTo(Corner), style);
    ASSERT_TRUE(stroke) << stroke.error().message;
    fungl::DrawList list;
    list.draw(*stroke);
    EXPECT_TRUE(std::empty(list.triangles()));
}

UNIT_TEST(Stroke, RejectsInvalidDashLengthsOffsetsAndExcessiveExpansion)
{
    fv::Path path;
    path.moveTo(Start).lineTo(Corner);
    constexpr float infinity = std::numeric_limits<float>::infinity();
    constexpr float nan = std::numeric_limits<float>::quiet_NaN();

    for (const float invalid : {-1.0F, 0.0F, infinity, nan})
    {
        ExpectInvalid(path, {.dashes = {1, invalid}});
    }

    ExpectInvalid(path, {.dashes = {1, 1}, .dashOffset = infinity});
    ExpectInvalid(path, {.dashOffset = nan});
    ExpectInvalid(path, {.dashes = {std::numeric_limits<float>::min()}});
    EXPECT_TRUE(fv::Stroke::create(path, {.dashes = {1, 1}}));
}

UNIT_TEST(Stroke, CopiesKeepIndependentColorsAndTheOriginalGeometryAfterPathEdits)
{
    constexpr fungl::Color cyan{.g = 1, .b = 1};
    constexpr fungl::Color red{.r = 1};
    fv::Path path;
    path.moveTo(Start).lineTo(Corner);
    auto original = fv::Stroke::create(path, {.color = cyan});
    ASSERT_TRUE(original);
    auto copy = *original;
    copy.color = red;
    path.lineTo(End);
    const auto edited = fv::Stroke::create(path);
    ASSERT_TRUE(edited);

    fungl::DrawList list;
    list.draw(*original);
    const auto count = std::size(list.triangles());
    ASSERT_GT(count, 0U);
    list.draw(copy);
    ASSERT_EQ(std::size(list.triangles()), count * 2);
    EXPECT_EQ(list.triangles().front().front().color, cyan);
    EXPECT_EQ(list.triangles()[count].front().color, red);
    list.clear();
    list.draw(*edited);
    EXPECT_GT(std::size(list.triangles()), count);
}

UNIT_TEST(Stroke, ClosesOnceAndSkipsRepeatedPointsAndEmptyContours)
{
    fv::Path path;
    path.moveTo(Start).moveTo(Start).lineTo(Start).lineTo(Corner).lineTo(Corner).lineTo(End).lineTo(Start).close().close();
    path.moveTo(Corner).lineTo(End);
    const auto stroke = fv::Stroke::create(path);
    ASSERT_TRUE(stroke);
    fungl::DrawList list;
    list.draw(*stroke);
    constexpr auto segments = 4UZ;
    EXPECT_EQ(std::size(list.triangles()), segments * 2);
}

UNIT_TEST(Stroke, LineToStartsANewContourAfterCloseAndTwoPointsPaintOnce)
{
    fv::Path path;
    path.lineTo(Start).lineTo(Corner).close().lineTo(End).lineTo(Start);
    const auto stroke = fv::Stroke::create(path);
    ASSERT_TRUE(stroke);
    fungl::DrawList list;
    list.draw(*stroke);
    constexpr auto segments = 2UZ;
    EXPECT_EQ(std::size(list.triangles()), segments * 2);
}

UNIT_TEST(Stroke, KeepsExactEndpointsWhenMixingCurvesAndLines)
{
    constexpr fungl::Point finish{.x = Start.x, .y = End.y};
    constexpr fungl::Point control{.x = 3, .y = -7};
    constexpr fungl::Point first{.x = 6, .y = 15};
    constexpr fungl::Point second{.x = 0, .y = 15};
    fv::Path path;
    path.moveTo(Start).quadraticTo(control, Corner).lineTo(End).cubicTo(first, second, finish);
    const auto stroke = fv::Stroke::create(path);
    ASSERT_TRUE(stroke) << stroke.error().message;
    fungl::DrawList list;
    list.draw(*stroke);
    const auto vertices = list.triangles() | std::views::join;

    for (const auto point : {Start, Corner, End, finish})
    {
        EXPECT_TRUE(std::ranges::any_of(vertices, [point](const auto& v) { return v.x == point.x && v.y == point.y; }));
    }

    // The quadratic bends above its chord and the cubic bends below it.
    EXPECT_TRUE(std::ranges::any_of(vertices, [](const auto& v) { return v.y < 0; }));
    EXPECT_TRUE(std::ranges::any_of(vertices, [](const auto& v) { return v.y > End.y + 2; }));
}

UNIT_TEST(Stroke, StartsAnInactiveContourAtTheCurveEndpoint)
{
    fv::Path quadratic;
    quadratic.quadraticTo(Corner, Start);
    ExpectInvalid(quadratic);
    EXPECT_TRUE(fv::Stroke::create(quadratic.lineTo(Corner)));

    fv::Path cubic;
    cubic.moveTo(Start).close().cubicTo(Start, Corner, End);
    ExpectInvalid(cubic);
    EXPECT_TRUE(fv::Stroke::create(cubic.lineTo(Corner)));
}

UNIT_TEST(Stroke, PreservesReturningCurvesAndSkipsConstantOnes)
{
    fv::Path loop;
    constexpr auto secondControl = End;
    loop.moveTo(Start).cubicTo(Corner, secondControl, Start).close();
    EXPECT_TRUE(fv::Stroke::create(loop));

    // The chord has zero length, but the quadratic reaches halfway to Corner.
    fv::Path returning;
    returning.moveTo(Start).quadraticTo(Corner, Start);
    EXPECT_TRUE(fv::Stroke::create(returning));

    fv::Path constant;
    constant.moveTo(Start).quadraticTo(Start, Start).cubicTo(Start, Start, Start);
    ExpectInvalid(constant);
    EXPECT_TRUE(fv::Stroke::create(constant.lineTo(End)));
}

UNIT_TEST(Stroke, RejectsNonFiniteCurveControlsEvenAfterAValidSegment)
{
    constexpr fungl::Point infinite{.x = std::numeric_limits<float>::infinity()};
    constexpr fungl::Point nan{.y = std::numeric_limits<float>::quiet_NaN()};
    ExpectInvalid(fv::Path{}.moveTo(Start).lineTo(Corner).quadraticTo(infinite, End));
    ExpectInvalid(fv::Path{}.moveTo(Start).lineTo(Corner).quadraticTo(nan, End));
    ExpectInvalid(fv::Path{}.moveTo(Start).lineTo(Corner).cubicTo(nan, Start, End));
    ExpectInvalid(fv::Path{}.moveTo(Start).lineTo(Corner).cubicTo(Start, infinite, End));
}

UNIT_TEST(Stroke, RejectsEmptyAndNonFinitePathsAndUnrepresentableSegments)
{
    fv::Path path;
    ExpectInvalid(path);
    ExpectInvalid(path.moveTo(Start).lineTo(Start).close());
    constexpr float infinity = std::numeric_limits<float>::infinity();
    constexpr float nan = std::numeric_limits<float>::quiet_NaN();
    constexpr float largest = std::numeric_limits<float>::max();
    ExpectInvalid(fv::Path{}.moveTo(Start).lineTo(Corner).lineTo({.x = infinity}));
    ExpectInvalid(fv::Path{}.moveTo({.y = nan}).lineTo(End));
    ExpectInvalid(fv::Path{}.moveTo({.x = -largest}).lineTo({.x = largest}));
}

UNIT_TEST(Stroke, RejectsInvalidStyleWithoutConsumingThePath)
{
    fv::Path path;
    path.moveTo(Start).lineTo(Corner).lineTo(End);
    constexpr float infinity = std::numeric_limits<float>::infinity();
    constexpr float nan = std::numeric_limits<float>::quiet_NaN();

    for (const float invalid : {-1.0F, 0.0F, infinity, nan})
    {
        ExpectInvalid(path, {.thickness = invalid});
        ExpectInvalid(path, {.miterLimit = invalid});
    }

    constexpr float belowOne = 0.5F;
    constexpr std::uint8_t unknown = 7;
    ExpectInvalid(path, {.miterLimit = belowOne});
    ExpectInvalid(path, {.color = {.a = nan}});
    ExpectInvalid(path, {.join = std::bit_cast<fv::LineJoin>(unknown)});
    ExpectInvalid(path, {.edges = std::bit_cast<fungl::EdgeMode>(unknown)});
    EXPECT_TRUE(fv::Stroke::create(path, {.miterLimit = 1.0F}));
}
