#include "Test.h"

import std;
import fungl;

#include "support/WindowTestAccess.h"

namespace
{
    using fungl::Camera;
    using fungl::Point;
    using fungl::RenderState;
    using fungl::Size;
    using fungl::Transform2D;
    using fungl::Viewport;
    using Scissor = std::array<int, 4>;

    constexpr Size Design{1280, 720};
    constexpr Size WindowSize{1024, 768};
    constexpr auto Invalid = std::numeric_limits<float>::quiet_NaN();

    static_assert(std::is_aggregate_v<Viewport> && std::is_aggregate_v<Camera> && std::is_aggregate_v<fungl::WindowOptions>);
    static_assert(!fungl::WindowOptions{}.logicalSize);
    static_assert(Transform2D::translation({3, 2}).apply({4, 5}) == Point{7, 7});
}

UNIT_TEST(ViewMapping, AffineInverseHandlesShearTranslationReflectionAndExtremeScales)
{
    constexpr Transform2D placement{.xx = 2, .xy = 3, .yx = 1, .yy = -0.5F, .tx = -20, .ty = 100};
    const auto inverse = placement.inverse();
    ASSERT_TRUE(inverse);
    EXPECT_EQ(inverse->apply(placement.apply({4, 8})), (Point{4, 8}));

    for (const auto scale : {1.0E-30F, 1.0E30F})
    {
        const auto matrix = Transform2D::scaling(scale, scale);
        const auto undo = matrix.inverse();
        ASSERT_TRUE(undo);
        EXPECT_FLOAT_EQ(undo->apply(matrix.apply({3, 0})).x, 3);
    }
}

UNIT_TEST(ViewMapping, RejectsSingularNonfiniteAndUnrepresentableInverses)
{
    constexpr Transform2D singular{.xx = 1, .xy = 2, .yx = 3, .yy = 6};
    EXPECT_FALSE(singular.inverse());
    EXPECT_FALSE(Transform2D::translation({Invalid, 0}).inverse());
    EXPECT_FALSE(Transform2D::scaling(std::numeric_limits<float>::denorm_min(), 1).inverse());
    const auto mapping = test::ResolveMapping(WindowSize, {}, {{.transform = singular}});
    EXPECT_FALSE(mapping.toLocal({1, 2}, WindowSize));
}

UNIT_TEST(ViewMapping, FitsRootAndExcludesMarginsWithHalfOpenEdges)
{
    const auto [fit, scissor] = test::MapRoot(WindowSize, Design, WindowSize);
    EXPECT_EQ(fit, (Transform2D{.xx = 0.8F, .yy = 0.8F, .ty = 96}));
    EXPECT_EQ(scissor, (Scissor{0, 96, 1024, 576}));
    const auto mapping = test::ResolveMapping(WindowSize, Design);
    EXPECT_EQ(mapping.size(), Design);
    EXPECT_EQ(mapping.toLocal({0, 96}, WindowSize), Point{});
    EXPECT_EQ(mapping.toLocal(fit.apply({100, 200}), WindowSize), (Point{100, 200}));
    EXPECT_FALSE(mapping.toLocal({0, 95.5F}, WindowSize));
    EXPECT_FALSE(mapping.toLocal({1024, 96}, WindowSize));
    EXPECT_FALSE(mapping.toLocal({512, 672}, WindowSize));
    EXPECT_FALSE(mapping.toLocal({Invalid, 100}, WindowSize));
    EXPECT_FALSE(mapping.toLocal({}, {0, 2}));
    EXPECT_FALSE(mapping.toLocal({}, {2, 0}));

    // A wider window changes the fitted axis of the same snapshot.
    constexpr Size wider{1600, 720};
    EXPECT_EQ(mapping.toLocal({160, 0}, wider), Point{});
    EXPECT_FALSE(mapping.toLocal({159, 0}, wider));
    EXPECT_FALSE(mapping.toLocal({1440, 0}, wider));
}

UNIT_TEST(ViewMapping, FractionalFitSharesHalfPixelEdgesAtBothTargetDensities)
{
    constexpr Size window{654, 600};
    constexpr Viewport left{.size = {960, 720}};
    constexpr Viewport right{.position = {960, 0}, .size = {320, 720}};
    EXPECT_EQ(test::MapRoot(window, Design, window, left).second, (Scissor{0, 116, 490, 368}));
    EXPECT_EQ(test::MapRoot(window, Design, window, right).second, (Scissor{490, 116, 164, 368}));
    EXPECT_EQ(test::MapRoot(window, Design, {1308, 1200}, right).second, (Scissor{981, 232, 327, 736}));
    EXPECT_FALSE(test::ResolveMapping(window, Design, {{.viewport = left}}).toLocal({490.5F, 300}, window));
    EXPECT_EQ(test::ResolveMapping(window, Design, {{.viewport = right}}).toLocal({490.5F, 300}, window), (Point{0, 360}));
}

UNIT_TEST(ViewMapping, ResponsiveDpiUsesSeparatePixelRatiosAndClampsToTarget)
{
    constexpr Size window{4732, 600};
    constexpr Size pixels{7098, 1200};
    constexpr Viewport pane{.position = {4731, 100}, .size = {5, 600}};
    const auto [fit, scissor] = test::MapRoot(window, {}, pixels, pane);
    EXPECT_EQ(fit, Transform2D{});
    EXPECT_EQ(scissor, (Scissor{7096, 200, 2, 1000}));
    EXPECT_EQ(test::MapRoot(window, {}, {}, pane).second, Scissor{});
    EXPECT_EQ(test::MapRoot({}, {}, pixels, pane).second, Scissor{});
}

UNIT_TEST(ViewMapping, ResponsiveReplayKeepsThePoseAndUsesTheCurrentRootBoundary)
{
    constexpr Size original{100, 80};
    constexpr Size expanded{200, 160};
    constexpr RenderState pose{.camera = Camera{.position = Point{}}};
    const auto recorded = test::ResolveMapping(original, {}, {pose});
    EXPECT_EQ(recorded.toLocal({50, 40}, expanded), Point{});
    EXPECT_EQ(test::ResolveMapping(expanded, {}, {pose}).toLocal({100, 80}, expanded), Point{});
    constexpr Viewport pane{.position = {90, 40}, .size = {50, 40}};
    const auto child = test::ResolveMapping(original, {}, {{.viewport = pane}});
    EXPECT_FALSE(child.toLocal({115, 60}, original));
    EXPECT_EQ(child.toLocal({115, 60}, expanded), (Point{25, 20}));
    EXPECT_FALSE(child.toLocal({140, 60}, expanded));
}

UNIT_TEST(ViewMapping, ChildResetsCameraAndModelWhileKeepingItsUnclippedOriginAndMidpoint)
{
    constexpr RenderState parent{.transform = Transform2D::translation({50, 42}),
                                 .viewport = Viewport{.position = {30, 20}, .size = {60, 50}},
                                 .camera = Camera{.rotation = 27, .zoom = 5}};
    constexpr RenderState child{.transform = Transform2D::translation({7, 6}), .viewport = Viewport{.position = {-10, 8}, .size = {55, 53}}};
    const auto mapping = test::ResolveMapping(WindowSize, {}, {parent, child});
    EXPECT_EQ(mapping.size(), child.viewport->size);
    EXPECT_EQ(mapping.toLocal({30, 28}, WindowSize), (Point{3, -6}));
    EXPECT_FALSE(mapping.toLocal({29, 28}, WindowSize));
    EXPECT_FALSE(mapping.toLocal({75, 28}, WindowSize));
    EXPECT_FALSE(mapping.toLocal({30, 70}, WindowSize));
    auto zoomed = child;
    zoomed.camera = Camera{.zoom = 2};
    const auto centered = test::ResolveMapping(WindowSize, {}, {parent, zoomed});
    EXPECT_EQ(centered.toLocal({47.5F, 54.5F}, WindowSize), (Point{20.5F, 20.5F}));
}

UNIT_TEST(ViewMapping, CameraLooksClockwiseAndComposesModelsBeforeProjection)
{
    constexpr Size window{100, 80};
    constexpr RenderState parent{.transform = Transform2D::translation({10, 20}),
                                 .camera = Camera{.position = Point{10, 20}, .rotation = 90, .zoom = 2}};
    constexpr RenderState local{.transform = Transform2D::scaling(2, 3)};
    const auto mapping = test::ResolveMapping(window, {}, {parent, local});
    const auto point = mapping.toLocal({50, 36}, window);
    ASSERT_TRUE(point);
    EXPECT_NEAR(point->x, 1, 0.00001F);
    EXPECT_NEAR(point->y, 0, 0.00001F);
    const auto reset = test::ResolveMapping(window, {}, {parent, local, {.camera = Camera{}}});
    const auto placed = reset.toLocal({12, 23}, window);
    ASSERT_TRUE(placed);
    EXPECT_NEAR(placed->x, 1, 0.00001F);
    EXPECT_NEAR(placed->y, 1, 0.00001F);
}

UNIT_TEST(ViewMapping, CameraErrorsCanBeOverriddenAndInvalidClipsRemainInvalid)
{
    for (const auto& camera :
         {Camera{.zoom = 0}, Camera{.zoom = -1}, Camera{.zoom = Invalid}, Camera{.rotation = Invalid}, Camera{.position = Point{0, Invalid}}})
    {
        const RenderState invalid{.camera = camera};
        EXPECT_FALSE(test::ResolveMapping(WindowSize, {}, {invalid}).toLocal({}, WindowSize));
        EXPECT_EQ(test::ResolveMapping(WindowSize, {}, {invalid, {.camera = Camera{}}}).toLocal({}, WindowSize), Point{});
    }

    constexpr RenderState valid{.viewport = Viewport{.size = WindowSize}};

    for (const auto& viewport : {Viewport{}, Viewport{.size = {-1, 20}}, Viewport{.position = {Invalid, 0}, .size = WindowSize}})
    {
        const auto clipped = test::ResolveMapping(WindowSize, {}, {valid, {.viewport = viewport}, valid});
        EXPECT_FALSE(clipped.toLocal({}, WindowSize));
    }
}
