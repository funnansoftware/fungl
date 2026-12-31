#include "Test.h"

import std;
import fungl;

#include "support/WindowTestAccess.h"

namespace
{
    using fungl::Camera;
    using fungl::CircleMask;
    using fungl::Point;
    using fungl::RenderState;
    using fungl::Size;
    using fungl::Transform2D;
    using fungl::Viewport;
    using Scissor = std::array<int, 4>;

    constexpr Size Design{.width = 1280, .height = 720};
    constexpr Size WindowSize{.width = 1024, .height = 768};
    constexpr auto Invalid = std::numeric_limits<float>::quiet_NaN();

    static_assert(std::is_aggregate_v<Viewport> && std::is_aggregate_v<Camera> && std::is_aggregate_v<fungl::WindowOptions>);
    static_assert(std::is_aggregate_v<CircleMask> && !Viewport{}.mask);
    static_assert(!fungl::WindowOptions{}.logicalSize);
    constexpr Point Origin{.x = 4, .y = 5};
    constexpr Point Translated{.x = 7, .y = 7};
    static_assert(Transform2D::translation({.x = 3, .y = 2}).apply(Origin) == Translated);
}

UNIT_TEST(ViewMapping, AffineInverseHandlesShearTranslationReflectionAndExtremeScales)
{
    constexpr Transform2D placement{.xx = 2, .xy = 3, .yx = 1, .yy = -0.5F, .tx = -20, .ty = 100};
    const auto inverse = placement.inverse();

    if (!inverse)
    {
        FAIL() << "Expected an invertible transform";
    }

    EXPECT_EQ(inverse->apply(placement.apply({4, 8})), (Point{4, 8}));

    for (const auto scale : {1.0E-30F, 1.0E30F})
    {
        const auto matrix = Transform2D::scaling(scale, scale);
        const auto undo = matrix.inverse();

        if (!undo)
        {
            FAIL() << "Expected an invertible scale";
        }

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

UNIT_TEST(ViewMapping, ProjectsAllFourCornersThroughTheSameClippedLogicalView)
{
    constexpr Size window{.width = 200, .height = 140};
    constexpr Size logical{.width = 100, .height = 50};
    constexpr Viewport pane{.position = {.x = 15, .y = 10}, .size = {.width = 30, .height = 20}};
    constexpr Transform2D skew{.xx = 1, .xy = -1, .yx = 1, .yy = 1, .tx = 5};
    constexpr fungl::Bounds box{.right = 20, .bottom = 10};
    const fungl::ViewMapping root{window, logical};
    EXPECT_EQ(root.size(), logical);
    EXPECT_EQ(root.nested({.camera = Camera{.zoom = 2}}).toLocal({100, 70}, window), (Point{.x = 50, .y = 25}));
    const auto mapping = root.nested({.viewport = pane});
    EXPECT_EQ(mapping.size(), pane.size);
    EXPECT_EQ(mapping.toLocal({30, 40}, window), Point{});
    EXPECT_EQ(mapping.toWindow(box, window, skew), (fungl::Bounds{.left = 30, .top = 40, .right = 80, .bottom = 80}));
    EXPECT_EQ(mapping.toWindow(box, logical, skew), (fungl::Bounds{.left = 15, .top = 10, .right = 40, .bottom = 30}));
    EXPECT_TRUE(mapping.toWindow(box, window, Transform2D::scaling(0, 1)).empty());
    EXPECT_TRUE(mapping.toWindow(box, {}, skew).empty());
    EXPECT_TRUE(mapping.toWindow({}, window).empty());
    EXPECT_TRUE(root.nested({.camera = Camera{.zoom = Invalid}}).toWindow(box, window).empty());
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
    constexpr Size wider{.width = 1600, .height = 720};
    EXPECT_EQ(mapping.toLocal({160, 0}, wider), Point{});
    EXPECT_FALSE(mapping.toLocal({159, 0}, wider));
    EXPECT_FALSE(mapping.toLocal({1440, 0}, wider));
}

UNIT_TEST(ViewMapping, FractionalFitSharesHalfPixelEdgesAtBothTargetDensities)
{
    constexpr Size window{.width = 654, .height = 600};
    constexpr Viewport left{.size = {.width = 960, .height = 720}};
    constexpr Viewport right{.position = {.x = 960, .y = 0}, .size = {.width = 320, .height = 720}};
    EXPECT_EQ(test::MapRoot(window, Design, window, left).second, (Scissor{0, 116, 490, 368}));
    EXPECT_EQ(test::MapRoot(window, Design, window, right).second, (Scissor{490, 116, 164, 368}));
    EXPECT_EQ(test::MapRoot(window, Design, {1308, 1200}, right).second, (Scissor{981, 232, 327, 736}));
    EXPECT_FALSE(test::ResolveMapping(window, Design, {{.viewport = left}}).toLocal({490.5F, 300}, window));
    EXPECT_EQ(test::ResolveMapping(window, Design, {{.viewport = right}}).toLocal({490.5F, 300}, window), (Point{0, 360}));
}

UNIT_TEST(ViewMapping, ResponsiveDpiUsesSeparatePixelRatiosAndClampsToTarget)
{
    constexpr Size window{.width = 4732, .height = 600};
    constexpr Size pixels{.width = 7098, .height = 1200};
    constexpr Viewport pane{.position = {.x = 4731, .y = 100}, .size = {.width = 5, .height = 600}};
    const auto [fit, scissor] = test::MapRoot(window, {}, pixels, pane);
    EXPECT_EQ(fit, Transform2D{});
    EXPECT_EQ(scissor, (Scissor{7096, 200, 2, 1000}));
    EXPECT_EQ(test::MapRoot(window, {}, {}, pane).second, Scissor{});
    EXPECT_EQ(test::MapRoot({}, {}, pixels, pane).second, Scissor{});
}

UNIT_TEST(ViewMapping, ResponsiveReplayKeepsThePoseAndUsesTheCurrentRootBoundary)
{
    constexpr Size original{.width = 100, .height = 80};
    constexpr Size expanded{.width = 200, .height = 160};
    constexpr RenderState pose{.camera = Camera{.position = Point{}}};
    const auto recorded = test::ResolveMapping(original, {}, {pose});
    EXPECT_EQ(recorded.toLocal({50, 40}, expanded), Point{});
    EXPECT_EQ(test::ResolveMapping(expanded, {}, {pose}).toLocal({100, 80}, expanded), Point{});
    constexpr Viewport pane{.position = {.x = 90, .y = 40}, .size = {.width = 50, .height = 40}};
    const auto child = test::ResolveMapping(original, {}, {{.viewport = pane}});
    EXPECT_FALSE(child.toLocal({115, 60}, original));
    EXPECT_EQ(child.toLocal({115, 60}, expanded), (Point{25, 20}));
    EXPECT_FALSE(child.toLocal({140, 60}, expanded));
}

UNIT_TEST(ViewMapping, ChildResetsCameraAndModelWhileKeepingItsUnclippedOriginAndMidpoint)
{
    constexpr RenderState parent{.transform = Transform2D::translation({.x = 50, .y = 42}),
                                 .viewport = Viewport{.position = {.x = 30, .y = 20}, .size = {.width = 60, .height = 50}},
                                 .camera = Camera{.rotation = 27, .zoom = 5}};
    constexpr RenderState child{.transform = Transform2D::translation({.x = 7, .y = 6}),
                                .viewport = Viewport{.position = {.x = -10, .y = 8}, .size = {.width = 55, .height = 53}}};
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

UNIT_TEST(ViewMapping, CircleMaskFollowsTheLogicalFitButIgnoresCameraAndObjectTransforms)
{
    constexpr Size logical{.width = 100, .height = 80};
    constexpr Size window{.width = 200, .height = 200};
    constexpr Viewport pane{
        .position = {.x = 10, .y = 5}, .size = {.width = 60, .height = 50}, .mask = CircleMask{.center = {.x = 20, .y = 20}, .radius = 10}};
    constexpr Camera camera{.position = Point{.x = 10, .y = 5}, .zoom = 2};
    constexpr Transform2D placement{.xx = 2, .yy = 0.5F, .tx = 3, .ty = 1};
    const fungl::ViewMapping root{logical, logical};
    const auto mapping = root.nested({.transform = placement, .viewport = pane, .camera = camera});

    // The fitted circle has center (60, 70) and radius 20. Its rim belongs to the mask.
    EXPECT_EQ(mapping.toLocal({60, 70}, window), (Point{1, 3}));
    EXPECT_EQ(mapping.toLocal({80, 70}, window), (Point{3.5F, 3}));
    EXPECT_EQ(mapping.toLocal({60, 90}, window), (Point{1, 13}));
    EXPECT_EQ(mapping.toLocal({72, 86}, window), (Point{2.5F, 11}));
    EXPECT_FALSE(mapping.toLocal({72.25F, 86}, window));

    // The strip crosses the rim even though its center and all four corners lie outside.
    constexpr fungl::Bounds strip{.left = 3, .top = -10, .right = 10, .bottom = 20};
    EXPECT_TRUE(mapping.toWindow(strip, window).encloses({.left = 76, .top = 64, .right = 79, .bottom = 76}));
    EXPECT_TRUE(mapping.toWindow({.left = 3, .top = 10, .right = 4, .bottom = 12}, window).empty());
}

UNIT_TEST(ViewMapping, ProjectedBoundsIncludeTheCircleRimButKeepBoxEdgesHalfOpen)
{
    constexpr Size size{.width = 20, .height = 20};
    constexpr Viewport pane{.size = size, .mask = CircleMask{.center = {.x = 10.5F, .y = 10.5F}, .radius = 5}};
    const auto mapping = fungl::ViewMapping{size}.nested({.viewport = pane});
    const auto disk = mapping.toWindow({.right = 20, .bottom = 20}, size);
    EXPECT_TRUE(disk.contains({15.5F, 10.5F}));
    EXPECT_TRUE(disk.contains({10.5F, 15.5F}));

    // A single pixel center touches the left edge of this box.
    const auto tangent = mapping.toWindow({.left = 15.5F, .right = 20, .bottom = 20}, size);
    EXPECT_TRUE(tangent.contains({15.5F, 10.5F}));
    EXPECT_FALSE(tangent.contains({16.5F, 10.5F}));
    EXPECT_TRUE(mapping.toWindow({.right = 5.5F, .bottom = 20}, size).empty());
    EXPECT_TRUE(mapping.toWindow({.right = 20, .bottom = 5.5F}, size).empty());
    EXPECT_FALSE(mapping.toWindow({.right = 15.5F, .bottom = 20}, size).contains({15.5F, 10.5F}));
}

UNIT_TEST(ViewMapping, NestedViewportIntersectsBothAncestorCirclesAndRectangles)
{
    constexpr Viewport outer{
        .position = {.x = 10, .y = 10}, .size = {.width = 35, .height = 40}, .mask = CircleMask{.center = {.x = 25, .y = 20}, .radius = 15}};
    constexpr Viewport inner{
        .position = {.x = 10, .y = -5}, .size = {.width = 40, .height = 40}, .mask = CircleMask{.center = {.x = 20, .y = 25}, .radius = 15}};
    constexpr Viewport child{.position = {.y = 20}, .size = {.width = 40, .height = 30}};
    const auto parent = test::ResolveMapping(WindowSize, {}, {{.viewport = outer}});
    const auto mapping = parent.nested({.viewport = inner}).nested({.viewport = child});

    // Centers are (35, 30) and (40, 30). Entering an unmasked child preserves both clips.
    EXPECT_EQ(mapping.toLocal({44, 42}, WindowSize), (Point{24, 17}));
    EXPECT_FALSE(mapping.toLocal({44, 43}, WindowSize)); // Outside the outer circle only.
    EXPECT_FALSE(mapping.toLocal({29, 41}, WindowSize)); // Outside the inner circle only.
    EXPECT_FALSE(mapping.toLocal({45, 30}, WindowSize)); // The outer pane ends here.
    EXPECT_FALSE(mapping.toLocal({40, 24}, WindowSize)); // Above the child.
    EXPECT_EQ(parent.toLocal({29, 41}, WindowSize), (Point{19, 31}));
}

UNIT_TEST(ViewMapping, EmptyAndNonfiniteCircleMasksStayClippedInChildren)
{
    constexpr auto infinity = std::numeric_limits<float>::infinity();
    const fungl::ViewMapping root{WindowSize};
    constexpr Viewport child{.size = WindowSize};

    for (const auto mask : {CircleMask{}, CircleMask{.radius = -1}, CircleMask{.radius = Invalid}, CircleMask{.radius = infinity},
                            CircleMask{.center = {.x = Invalid}, .radius = 10}, CircleMask{.center = {.y = -infinity}, .radius = 10}})
    {
        const auto pane = root.nested({.viewport = Viewport{.size = WindowSize, .mask = mask}});
        EXPECT_FALSE(pane.toLocal({}, WindowSize));
        EXPECT_FALSE(pane.nested({.viewport = child}).toLocal({}, WindowSize));
        EXPECT_TRUE(pane.toWindow({.right = 10, .bottom = 10}, WindowSize).empty());
    }
}

UNIT_TEST(ViewMapping, CameraLooksClockwiseAndComposesModelsBeforeProjection)
{
    constexpr Size window{.width = 100, .height = 80};
    constexpr RenderState parent{.transform = Transform2D::translation({.x = 10, .y = 20}),
                                 .camera = Camera{.position = Point{.x = 10, .y = 20}, .rotation = 90, .zoom = 2}};
    constexpr RenderState local{.transform = Transform2D::scaling(2, 3)};
    const auto mapping = test::ResolveMapping(window, {}, {parent, local});
    const auto point = mapping.toLocal({.x = 50, .y = 36}, window);

    if (!point)
    {
        FAIL() << "Expected a valid point";
    }

    EXPECT_NEAR(point->x, 1, 0.00001F);
    EXPECT_NEAR(point->y, 0, 0.00001F);
    const auto reset = test::ResolveMapping(window, {}, {parent, local, {.camera = Camera{}}});
    const auto placed = reset.toLocal({.x = 12, .y = 23}, window);

    if (!placed)
    {
        FAIL() << "Expected a local point after resetting the camera";
    }

    EXPECT_NEAR(placed->x, 1, 0.00001F);
    EXPECT_NEAR(placed->y, 1, 0.00001F);
}

UNIT_TEST(ViewMapping, HitsOnlyTheTileStartingAtASharedEdgeThroughTheCamera)
{
    constexpr Size window{.width = 100, .height = 80};
    constexpr Camera camera{.position = Point{.x = 12, .y = 4}, .zoom = 2};
    constexpr fungl::Bounds left{.left = 8, .top = 0, .right = 16, .bottom = 8};
    constexpr fungl::Bounds right{.left = 16, .top = 0, .right = 24, .bottom = 8};
    const auto mapping = test::ResolveMapping(window, {}, {{.camera = camera}});

    // The shared edge is four units to the right of the camera, eight in the window.
    const auto before = mapping.toLocal({.x = 57, .y = 40}, window);
    const auto edge = mapping.toLocal({.x = 58, .y = 40}, window);

    if (!before || !edge)
    {
        FAIL() << "Expected both pointers to map into the view";
    }

    EXPECT_TRUE(left.contains(*before));
    EXPECT_FALSE(right.contains(*before));
    EXPECT_FALSE(left.contains(*edge));
    EXPECT_TRUE(right.contains(*edge));
}

UNIT_TEST(ViewMapping, CameraErrorsCanBeOverriddenAndInvalidClipsRemainInvalid)
{
    for (const auto& camera : {Camera{.zoom = 0}, Camera{.zoom = -1}, Camera{.zoom = Invalid}, Camera{.rotation = Invalid},
                               Camera{.position = Point{.x = 0, .y = Invalid}}})
    {
        const RenderState invalid{.camera = camera};
        EXPECT_FALSE(test::ResolveMapping(WindowSize, {}, {invalid}).toLocal({}, WindowSize));
        EXPECT_EQ(test::ResolveMapping(WindowSize, {}, {invalid, {.camera = Camera{}}}).toLocal({}, WindowSize), Point{});
    }

    constexpr RenderState valid{.viewport = Viewport{.size = WindowSize}};

    for (const auto& viewport :
         {Viewport{}, Viewport{.size = {.width = -1, .height = 20}}, Viewport{.position = {.x = Invalid, .y = 0}, .size = WindowSize}})
    {
        const auto clipped = test::ResolveMapping(WindowSize, {}, {valid, {.viewport = viewport}, valid});
        EXPECT_FALSE(clipped.toLocal({}, WindowSize));
    }
}
