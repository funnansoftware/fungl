#include "Test.h"

import std;
import fungl;
import fungl.scene;

namespace
{
    struct Dial
    {
        mutable int captures{};

        auto draw(fungl::DrawList& list) const -> void
        {
            ++captures;
            constexpr fungl::Point center{.x = 16.25F, .y = 15.5F};
            constexpr fungl::Line tick{.start = {.x = 1, .y = 2}, .end = center};
            constexpr fungl::Ellipse face{.center = center, .radiusX = 15, .radiusY = 12, .color = {.b = 1, .a = 0.5F}, .outline = {.thickness = 1}};
            constexpr fungl::Arc range{.center = center, .radius = 9, .startAngle = 5, .sweepAngle = 320, .color = {.g = 1}};
            constexpr fungl::Circle hub{.center = center, .radius = 3, .color = {.r = 1}};
            constexpr fungl::Line needle{.start = center, .end = {.x = 30, .y = 24}, .cap = fungl::LineCap::Round};
            list.draw(tick);
            list.draw(face);
            list.draw(range);
            list.draw(hub);
            list.draw(needle);
        }
    };

    [[nodiscard]] auto Capture(fungl::RenderTexture& target) -> std::expected<fungl::Image, fungl::Error>
    {
        return target.display().and_then([&target] { return target.capture(); });
    }

    [[nodiscard]] auto PixelAt(const fungl::Image& image, int x, int y) -> fungl::Pixel
    {
        const auto pixel = image.getPixel(x, y);
        EXPECT_TRUE(pixel) << pixel.error().message;
        return pixel.value_or(fungl::Pixel{});
    }
}

GPU_TEST(CurveRendering, SplitsFractionalCoverageBetweenFillAndInwardOutline)
{
    constexpr fungl::Size size{.width = 80, .height = 32};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Color fill{.r = 1, .a = 0.5F};
    constexpr fungl::Outline border{.color = {.g = 1, .a = 0.5F}, .thickness = 0.5F};
    constexpr fungl::Circle circle{.center = {.x = 16.5F, .y = 16.5F}, .radius = 12.25F, .color = fill, .outline = border};
    constexpr fungl::Ellipse ellipse{.center = {.x = 56.5F, .y = 16.5F}, .radiusX = 17.25F, .radiusY = 10.25F, .color = fill, .outline = border};
    const fungl::RenderScope smooth{*target, {.edges = fungl::EdgeMode::Smooth}};
    target->draw(circle);
    target->draw(ellipse);
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;

    // Each axis tip spans 1/4 fill and 1/2 outline in the last pixel.
    // Both contributions have half opacity and cover disjoint areas.
    for (const auto pixel : {PixelAt(*image, 28, 16), PixelAt(*image, 4, 16), PixelAt(*image, 73, 16), PixelAt(*image, 56, 26)})
    {
        EXPECT_NEAR(pixel.r, 32, 2);
        EXPECT_NEAR(pixel.g, 64, 2);
    }

    EXPECT_NEAR(PixelAt(*image, 16, 16).r, 128, 1);
    EXPECT_NEAR(PixelAt(*image, 56, 16).r, 128, 1);
    EXPECT_EQ(PixelAt(*image, 74, 16).g, 0);
}

GPU_TEST(CurveRendering, KeepsAThinEllipseOutlineNormalToTheCurve)
{
    constexpr fungl::Size size{.width = 32, .height = 48};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Ellipse ring{
        .radiusX = 20, .radiusY = 10, .color = {.a = 0}, .outline = {.color = {.r = 1}, .thickness = 0.25F}, .edges = fungl::EdgeMode::Smooth};
    constexpr auto place = fungl::Transform2D::translation({.x = 16.5F, .y = 24.5F});
    constexpr float quarterTurn = 90;
    target->draw(ring, {.transform = place * fungl::Transform2D::rotation(quarterTurn)});
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;

    // Local (12,8) is on the ellipse, with normal (3,8) / sqrt(73). A quarter-pixel
    // strip cuts through this pixel from side to side, covering 0.25 * sqrt(73) / 8.
    EXPECT_NEAR(PixelAt(*image, 8, 36).r, 68, 3);
    EXPECT_NEAR(PixelAt(*image, 16, 44).r, 64, 3);
    EXPECT_NEAR(PixelAt(*image, 26, 24).r, 64, 3);
    EXPECT_EQ(PixelAt(*image, 16, 24).r, 0);
}

GPU_TEST(CurveRendering, ResolvesEdgesForEachReplayOfTheSameCurves)
{
    constexpr fungl::Size size{.width = 48, .height = 80};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    fungl::RenderList list;
    constexpr fungl::Circle circle{.center = {.x = 7.5F, .y = 8.5F}, .radius = 6.75F};
    constexpr fungl::Ellipse ellipse{.center = {.x = 23.5F, .y = 8.5F}, .radiusX = 6.75F, .radiusY = 5.5F};
    constexpr fungl::Arc arc{.center = {.x = 39.5F, .y = 8.5F}, .radius = 6.25F, .startAngle = 315, .sweepAngle = 90};
    const auto id = list.add(circle);
    std::ignore = list.add(ellipse);
    std::ignore = list.add(arc);
    constexpr float spacing = 16;
    const fungl::RenderScope smooth{*target, {.edges = fungl::EdgeMode::Smooth}};
    target->draw(list);
    target->draw(list, {.transform = {.ty = spacing}, .edges = fungl::EdgeMode::Hard});
    auto hard = circle;
    hard.edges = fungl::EdgeMode::Hard;
    ASSERT_TRUE(list.update(id, hard));
    target->draw(list, {.transform = {.ty = 2 * spacing}});
    ASSERT_TRUE(list.update(id, circle));
    target->draw(list, {.transform = {.ty = 3 * spacing}});
    auto smaller = circle;
    smaller.radius -= 2;
    ASSERT_TRUE(list.update(id, smaller));
    target->draw(list, {.transform = {.ty = 4 * spacing}});
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;

    // All three right edges end a quarter of a pixel past the column boundary.
    for (const int x : {14, 30, 46})
    {
        SCOPED_TRACE(x);
        EXPECT_NEAR(PixelAt(*image, x, 8).r, 64, 4);
        EXPECT_EQ(PixelAt(*image, x, 24).r, 0);
        EXPECT_EQ(PixelAt(*image, x - 1, 24).r, 255);
    }

    EXPECT_EQ(PixelAt(*image, 14, 40).r, 0);
    EXPECT_NEAR(PixelAt(*image, 30, 40).r, 64, 4);
    EXPECT_NEAR(PixelAt(*image, 14, 56).r, 64, 4);
    EXPECT_EQ(PixelAt(*image, 14, 72).r, 0);
    EXPECT_NEAR(PixelAt(*image, 12, 72).r, 64, 4);
}

GPU_TEST(CurveRendering, PreservesMixedMaterialsAroundReplacedContoursWithoutRecapturing)
{
    constexpr fungl::Size size{.width = 32, .height = 32};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    fungl::RenderList list;
    const Dial dial;
    std::ignore = list.add(dial);

    for (const auto mode : {fungl::EdgeMode::Smooth, fungl::EdgeMode::Hard, fungl::EdgeMode::Smooth})
    {
        target->clear();
        target->draw(list, {.edges = mode});
        const auto actual = Capture(*target);
        ASSERT_TRUE(actual) << actual.error().message;
        EXPECT_EQ(dial.captures, 1);
        EXPECT_GT(PixelAt(*actual, 16, 14).r, 0);

        target->clear();
        target->draw(Dial{}, {.edges = mode});
        const auto expected = Capture(*target);
        ASSERT_TRUE(expected) << expected.error().message;
        EXPECT_TRUE(std::ranges::equal(actual->pixels(), expected->pixels()));
    }
}

GPU_TEST(CurveRendering, KeepsTheOppositeCapFromClippingAStretchedPixelArc)
{
    constexpr fungl::Size size{.width = 48, .height = 32};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Arc arc{.radius = 10, .startAngle = 45, .sweepAngle = 180, .units = fungl::StrokeUnits::Pixels};
    constexpr fungl::Transform2D stretch{.xx = 2, .tx = 24.5F, .ty = 16.5F};
    target->draw(arc, {.transform = stretch, .edges = fungl::EdgeMode::Smooth});
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;
    EXPECT_EQ(PixelAt(*image, 24, 26).r, 255);
    EXPECT_EQ(PixelAt(*image, 4, 16).r, 255);
    EXPECT_EQ(PixelAt(*image, 24, 6).r, 0);
    EXPECT_EQ(PixelAt(*image, 44, 16).r, 0);
}

GPU_TEST(CurveRendering, MovesBothFlatCapsSmoothlyAcrossZeroDegrees)
{
    constexpr fungl::Size size{.width = 80, .height = 80};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Arc arc{.radius = 32, .sweepAngle = 90, .thickness = 4, .edges = fungl::EdgeMode::Smooth};
    constexpr auto place = fungl::Transform2D::translation({.x = 40.5F, .y = 40.5F});

    // A quarter-pixel step at the start cap moves the end cap the same distance to the left.
    const float step = std::atan(0.25F / arc.radius) * 180 / std::numbers::pi_v<float>;

    for (const int frame : {-1, 0, 1})
    {
        SCOPED_TRACE(frame);
        target->clear();
        target->draw(arc, {.transform = place * fungl::Transform2D::rotation(static_cast<float>(frame) * step)});
        const auto image = Capture(*target);
        ASSERT_TRUE(image) << image.error().message;
        EXPECT_NEAR(PixelAt(*image, 72, 40).r, 128 - (frame * 64), 1);
        EXPECT_NEAR(PixelAt(*image, 40, 72).r, 128 + (frame * 64), 1);
    }
}

GPU_TEST(CurveRendering, BlendsALongNegativeSweepOverAClosedRingOnce)
{
    constexpr fungl::Size size{.width = 32, .height = 32};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Point center{.x = 15.5F, .y = 15.5F};
    constexpr fungl::Arc ring{
        .center = center, .radius = 10, .sweepAngle = 450, .thickness = 2, .color = {.r = 1, .a = 0.5F}, .cap = fungl::LineCap::Round};
    constexpr fungl::Arc sweep{.center = center, .radius = 10, .startAngle = 45, .sweepAngle = -270, .thickness = 2, .color = {.g = 1, .a = 0.5F}};
    const fungl::RenderScope smooth{*target, {.edges = fungl::EdgeMode::Smooth}};
    target->draw(ring);
    target->draw(sweep);
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;

    // The first ring has no seam at the positive X axis. The second leaves only the bottom quadrant open.
    for (const auto pixel : {PixelAt(*image, 25, 15), PixelAt(*image, 15, 5), PixelAt(*image, 5, 15)})
    {
        EXPECT_NEAR(pixel.r, 64, 1);
        EXPECT_NEAR(pixel.g, 128, 1);
    }

    EXPECT_NEAR(PixelAt(*image, 15, 25).r, 128, 1);
    EXPECT_EQ(PixelAt(*image, 15, 25).g, 0);
    EXPECT_EQ(PixelAt(*image, 15, 15).r, 0);
}

GPU_TEST(CurveRendering, DistinguishesFlatSquareAndRoundExtensionsAtBothEnds)
{
    constexpr fungl::Size size{.width = 32, .height = 96};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Arc arc{.center = {.x = 16, .y = 16}, .radius = 10, .sweepAngle = 90, .thickness = 8, .edges = fungl::EdgeMode::Smooth};
    constexpr float spacing = 32;
    target->draw(arc);
    auto extended = arc;
    extended.cap = fungl::LineCap::Square;
    target->draw(extended, {.transform = {.ty = spacing}});
    extended.cap = fungl::LineCap::Round;
    target->draw(extended, {.transform = {.ty = 2 * spacing}});
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;

    // Sample along each tangent, then in the outer corner of a square extension.
    EXPECT_EQ(PixelAt(*image, 26, 13).r, 0);
    EXPECT_EQ(PixelAt(*image, 13, 26).r, 0);
    EXPECT_EQ(PixelAt(*image, 26, 77).r, 255);
    EXPECT_EQ(PixelAt(*image, 13, 90).r, 255);
    EXPECT_EQ(PixelAt(*image, 29, 44).r, 255);
    EXPECT_EQ(PixelAt(*image, 12, 61).r, 255);
    EXPECT_EQ(PixelAt(*image, 29, 76).r, 0);
    EXPECT_EQ(PixelAt(*image, 12, 93).r, 0);
}

GPU_TEST(CurveRendering, ClipsStretchedArcsAndZoomsOnlyLocalWidths)
{
    constexpr fungl::Size size{.width = 48, .height = 48};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    fungl::scene::Scene scene;
    const auto root = scene.root();
    ASSERT_TRUE(scene.setTransform(root, fungl::Transform2D::scaling(2, 1)));
    ASSERT_TRUE(scene.add(root, fungl::Arc{.radius = 6, .sweepAngle = 180}));
    ASSERT_TRUE(scene.add(root, fungl::Arc{.radius = 6, .sweepAngle = -180, .units = fungl::StrokeUnits::Pixels}));
    constexpr fungl::Viewport pane{.position = {.x = 4, .y = 4}, .size = {.width = 40, .height = 40}};
    constexpr fungl::Camera camera{.position = fungl::Point{}, .zoom = 2};
    target->draw(scene, {.viewport = pane, .camera = camera, .edges = fungl::EdgeMode::Smooth});
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;

    // The centerline spans 24 pixels on either side of (24,24) and reaches rows 12 and 36.
    EXPECT_NEAR(PixelAt(*image, 24, 11).r, 128, 3);
    EXPECT_NEAR(PixelAt(*image, 24, 12).r, 128, 3);
    EXPECT_NEAR(PixelAt(*image, 24, 35).r, 255, 3);
    EXPECT_NEAR(PixelAt(*image, 24, 36).r, 255, 3);
    EXPECT_EQ(PixelAt(*image, 24, 37).r, 0);
    EXPECT_GT(PixelAt(*image, 4, 31).r, 0);
    EXPECT_EQ(PixelAt(*image, 3, 30).r, 0);
}
