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

    auto ExpectInvalid(const fv::Path& path, fv::StrokeStyle style = {}) -> void
    {
        const auto result = fv::Stroke::create(path, style);
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, fungl::ErrorCode::InvalidStroke);
        EXPECT_FALSE(std::empty(result.error().message));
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
