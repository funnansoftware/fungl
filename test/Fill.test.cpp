#include "Test.h"

import std;
import fungl;
import fungl.scene;
import fungl.vector;

namespace
{
    namespace fv = fungl::vector;

    static_assert(fungl::Drawable<fv::Fill>);
    static_assert(std::copyable<fv::Fill>);

    constexpr fungl::Point Left{.x = -8, .y = 0};
    constexpr fungl::Point Right{.x = 8, .y = 0};
    constexpr fungl::Point Bottom{.x = 0, .y = 8};

    auto ExpectInvalid(const fv::Path& path, const fv::FillStyle& style = {}) -> void
    {
        const auto result = fv::Fill::create(path, style);
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, fungl::ErrorCode::InvalidFill);
        EXPECT_FALSE(std::empty(result.error().message));
    }
}

UNIT_TEST(Fill, DefaultsToWhiteNonZeroWindingAndInheritedEdges)
{
    constexpr fv::FillStyle style;
    constexpr fungl::Color white{.r = 1, .g = 1, .b = 1};
    EXPECT_EQ(style.color, white);
    EXPECT_EQ(style.rule, fv::FillRule::NonZero);
    EXPECT_FALSE(style.edges);
}

UNIT_TEST(Fill, ImplicitlyClosesOpenContoursAndIgnoresRepeatedPointsAndEmptyContours)
{
    fv::Path path;
    path.moveTo(Left).close().moveTo(Left).lineTo(Right).lineTo(Right).lineTo(Bottom).moveTo(Left);
    const auto fill = fv::Fill::create(path);
    ASSERT_TRUE(fill) << fill.error().message;
    fungl::DrawList list;
    list.draw(*fill);
    EXPECT_FALSE(std::empty(list.triangles()));
}

UNIT_TEST(Fill, CopiesRetainGeometryAndIndependentColorsAfterPathEdits)
{
    constexpr fungl::Color cyan{.g = 1, .b = 1};
    constexpr fungl::Color red{.r = 1};
    fv::Path path;
    path.moveTo(Left).lineTo(Right).lineTo(Bottom).close();
    const auto original = fv::Fill::create(path, {.color = cyan, .edges = fungl::EdgeMode::Smooth});
    ASSERT_TRUE(original);
    auto copy = *original;
    copy.color = red;
    constexpr fungl::Point upperTip{.x = 0, .y = -80};
    path.moveTo(Left).lineTo(upperTip).lineTo(Right).close();
    const auto edited = fv::Fill::create(path);
    ASSERT_TRUE(edited);

    EXPECT_EQ(original->color, cyan);
    EXPECT_EQ(copy.color, red);
    fungl::scene::Scene scene;
    const auto node = scene.add(scene.root(), copy);
    ASSERT_TRUE(node);
    const auto before = scene.localBounds(*node);
    ASSERT_TRUE(before);
    constexpr fungl::Point above{.x = 0, .y = -40};
    EXPECT_TRUE(before->contains({.x = 0, .y = 1}));
    EXPECT_FALSE(before->contains(above));
    ASSERT_TRUE(scene.update(*node, *edited));
    const auto after = scene.localBounds(*node);
    ASSERT_TRUE(after);
    EXPECT_TRUE(after->contains(above));
}

UNIT_TEST(Fill, RetainedBoundsIncludeBothQuadraticAndCubicExtrema)
{
    constexpr fungl::Point upper{.y = -12};
    constexpr fungl::Point lowerRight{.x = Right.x, .y = 8};
    constexpr fungl::Point lowerLeft{.x = Left.x, .y = 8};
    fv::Path path;
    path.moveTo(Left).quadraticTo(upper, Right).cubicTo(lowerRight, lowerLeft, Left).close();
    const auto fill = fv::Fill::create(path, {.rule = fv::FillRule::EvenOdd, .edges = fungl::EdgeMode::Hard});
    ASSERT_TRUE(fill) << fill.error().message;
    fungl::scene::Scene scene;
    const auto node = scene.add(scene.root(), *fill);
    ASSERT_TRUE(node);
    const auto bounds = scene.localBounds(*node);
    ASSERT_TRUE(bounds);
    // All endpoints lie on y = 0. Both curves reach their extrema at t = 1/2.
    constexpr fungl::Bounds extent{.left = Left.x, .top = -6, .right = Right.x, .bottom = 6};
    EXPECT_TRUE(bounds->encloses(extent));
}

UNIT_TEST(Fill, AcceptsSelfIntersectionsAndCancellingContoursWithZeroSignedArea)
{
    constexpr fungl::Point upper{.y = -8};
    fv::Path bowTie;
    bowTie.moveTo(Left).lineTo(Right).lineTo(Bottom).lineTo(upper).close();
    fv::Path cancelled;
    cancelled.moveTo(Left).lineTo(Right).lineTo(Bottom).close();
    cancelled.moveTo(Left).lineTo(Bottom).lineTo(Right).close();

    for (const auto rule : {fv::FillRule::NonZero, fv::FillRule::EvenOdd})
    {
        const auto fill = fv::Fill::create(bowTie, {.rule = rule});
        ASSERT_TRUE(fill);
        fungl::DrawList list;
        list.draw(*fill);
        EXPECT_FALSE(std::empty(list.triangles()));
        EXPECT_TRUE(fv::Fill::create(cancelled, {.rule = rule}));
    }
}

UNIT_TEST(Fill, RejectsEmptyAndCollinearContoursButAcceptsReturningCubicLoops)
{
    fv::Path path;
    ExpectInvalid(path);
    ExpectInvalid(path.moveTo(Left).lineTo(Left).close());
    ExpectInvalid(path.moveTo(Left).lineTo(Right).close());
    ExpectInvalid(path.moveTo(Left).lineTo({}).lineTo(Right).close());
    ExpectInvalid(path.moveTo(Left).quadraticTo({}, Right).cubicTo({}, Right, Left));
    constexpr fungl::Point control{.x = 1, .y = 3};
    ExpectInvalid(fv::Path{}.moveTo({}).quadraticTo(control, control * 2));
    EXPECT_TRUE(fv::Fill::create(path.moveTo(Left).cubicTo(Right, Bottom, Left)));
}

UNIT_TEST(Fill, RejectsNonFinitePointsAndControlsEvenAfterAValidContour)
{
    constexpr fungl::Point infinite{.x = std::numeric_limits<float>::infinity()};
    constexpr fungl::Point nan{.y = std::numeric_limits<float>::quiet_NaN()};
    fv::Path path;
    path.moveTo(Left).lineTo(Right).lineTo(Bottom).close().moveTo(Left);
    ExpectInvalid(fv::Path{path}.lineTo(nan));
    ExpectInvalid(fv::Path{path}.quadraticTo(infinite, Right));
    ExpectInvalid(fv::Path{path}.cubicTo(nan, Bottom, Right));
    ExpectInvalid(fv::Path{path}.cubicTo(Bottom, infinite, Right));
    constexpr float limit = std::numeric_limits<float>::max();
    ExpectInvalid(fv::Path{}.moveTo({.x = -limit}).lineTo({.x = limit}).lineTo(Bottom));
}

UNIT_TEST(Fill, RejectsInvalidStylesWithoutConsumingThePath)
{
    fv::Path path;
    path.moveTo(Left).lineTo(Right).lineTo(Bottom);
    constexpr float nan = std::numeric_limits<float>::quiet_NaN();
    constexpr std::uint8_t unknown = 7;
    ExpectInvalid(path, {.color = {.a = nan}});
    ExpectInvalid(path, {.rule = std::bit_cast<fv::FillRule>(unknown)});
    ExpectInvalid(path, {.edges = std::bit_cast<fungl::EdgeMode>(unknown)});
    EXPECT_TRUE(fv::Fill::create(path));
}
