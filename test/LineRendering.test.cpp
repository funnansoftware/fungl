#include "Test.h"

import std;
import fungl;
import fungl.scene;

namespace
{
    constexpr fungl::Line Stroke{.start = {.x = 2, .y = 2.25F}, .end = {.x = 14, .y = 2.25F}, .color = {.r = 1, .a = 0.5F}};
    constexpr float StrokeSpacing = 4;

    struct Pair
    {
        fungl::Line first;

        auto draw(fungl::DrawList& list) const -> void
        {
            list.draw(first);
            auto second = first;
            second.start.y += StrokeSpacing;
            second.end.y += StrokeSpacing;
            second.edges = fungl::EdgeMode::Hard;
            list.draw(second);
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

    // Capture returns straight alpha, so the red must stay saturated even at partial coverage.
    auto ExpectRed(fungl::Pixel pixel, int alpha) -> void
    {
        EXPECT_NEAR(pixel.a, alpha, 1);
        EXPECT_EQ(pixel.r, alpha == 0 ? 0 : 255);
    }

    // At y = 2.25 a one-pixel stroke covers a quarter of row 1 and three quarters of row 2.
    auto ExpectStrokes(fungl::RenderTexture& target, std::span<const fungl::EdgeMode> modes) -> void
    {
        const auto image = Capture(target);
        ASSERT_TRUE(image) << image.error().message;
        constexpr std::array smooth{0, 32, 96, 0};
        constexpr std::array hard{0, 0, 128, 0};
        constexpr int column = 8;
        int row{};

        for (const auto mode : modes)
        {
            for (const auto alpha : mode == fungl::EdgeMode::Smooth ? smooth : hard)
            {
                SCOPED_TRACE(row);
                ExpectRed(PixelAt(*image, column, row++), alpha);
            }
        }
    }
}

GPU_TEST(LineRendering, KeepsOnePixelUnderLogicalScalingAndEndpointReversal)
{
    constexpr fungl::Size size{.width = 320, .height = 240};
    constexpr fungl::Size logical{.width = 16, .height = 16};
    auto window = fungl::Window::create({.size = size, .logicalSize = logical, .enableScreenshots = true});
    ASSERT_TRUE(window) << window.error().message;
    constexpr fungl::Line line{.start = {.x = 2, .y = 8}, .end = {.x = 14, .y = 8}, .units = fungl::StrokeUnits::Pixels};
    window->draw(line);
    auto reversed = line;
    std::swap(reversed.start, reversed.end);
    reversed.color = {.g = 1};
    window->draw(reversed);
    ASSERT_TRUE(window->display());
    const auto image = window->capture();
    ASSERT_TRUE(image) << image.error().message;
    const auto [width, height] = image->size();
    int lit{};

    for (const int y : std::views::iota(0, height))
    {
        const auto pixel = PixelAt(*image, width / 2, y);
        EXPECT_EQ(pixel.r, 0);

        if (pixel.g != 0)
        {
            EXPECT_EQ(pixel.g, 255);
            ++lit;
        }
    }

    EXPECT_EQ(lit, 1);
}

GPU_TEST(LineRendering, ResolvesShapeAndDrawOverridesInsideASmoothScope)
{
    constexpr fungl::Size size{.width = 16, .height = 20};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    target->clear({.a = 0});

    {
        const fungl::RenderScope smooth{*target, {.edges = fungl::EdgeMode::Smooth}};
        target->draw(Pair{.first = Stroke});
        target->draw(Stroke, {.transform = {.ty = 2 * StrokeSpacing}, .edges = fungl::EdgeMode::Hard});
        auto line = Stroke;
        line.edges = fungl::EdgeMode::Smooth;
        target->draw(line, {.transform = {.ty = 3 * StrokeSpacing}, .edges = fungl::EdgeMode::Hard});
    }

    target->draw(Stroke, {.transform = {.ty = 4 * StrokeSpacing}});
    using enum fungl::EdgeMode;
    ExpectStrokes(*target, std::array{Smooth, Hard, Hard, Smooth, Hard});
}

GPU_TEST(LineRendering, ResolvesEdgesAtReplayAndKeepsQueuedVersionsAcrossUpdates)
{
    constexpr fungl::Size size{.width = 16, .height = 12};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    target->clear({.a = 0});
    fungl::RenderList list;
    const auto id = list.add(Stroke);
    using enum fungl::EdgeMode;
    target->draw(list);
    ExpectStrokes(*target, std::array{Hard});

    target->clear({.a = 0});
    target->draw(list, {.edges = Smooth});
    target->draw(list, {.transform = {.ty = StrokeSpacing}});
    auto line = Stroke;
    line.edges = Hard;
    ASSERT_TRUE(list.update(id, line));
    ASSERT_TRUE(list.setTransform(id, {.ty = 2 * StrokeSpacing}));
    target->draw(list, {.edges = Smooth});
    ExpectStrokes(*target, std::array{Smooth, Hard, Hard});
}

GPU_TEST(LineRendering, BlendsOverlappingStrokesInOrderAcrossRetainedViews)
{
    constexpr fungl::Size size{.width = 16, .height = 8};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    fungl::RenderList list;
    std::ignore = list.add(Stroke);
    auto second = Stroke;
    second.color = {.g = 1, .a = Stroke.color.a};
    std::ignore = list.add(second);
    const fungl::RenderScope smooth{*target, {.edges = fungl::EdgeMode::Smooth}};
    target->draw(list);
    target->draw(list, {.transform = {.ty = StrokeSpacing}, .blend = fungl::BlendMode::Additive});
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;

    // Each stroke contributes 3/4 coverage times 1/2 opacity. Source-over
    // attenuates red by 5/8 when green arrives, additive keeps all of it.
    constexpr int lowerRow = 6;
    const auto alpha = PixelAt(*image, size.width / 2, 2);
    const auto additive = PixelAt(*image, size.width / 2, lowerRow);
    EXPECT_NEAR(alpha.r, 60, 1);
    EXPECT_NEAR(alpha.g, 96, 1);
    EXPECT_NEAR(additive.r, 96, 1);
    EXPECT_NEAR(additive.g, 96, 1);
}

GPU_TEST(LineRendering, ClipsZoomedSceneAndScalesOnlyLocalWidths)
{
    constexpr fungl::Size size{.width = 48, .height = 32};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    fungl::scene::Scene scene;
    const auto root = scene.root();
    ASSERT_TRUE(scene.setTransform(root, fungl::Transform2D::scaling(1, 2)));
    ASSERT_TRUE(scene.add(root, fungl::Line{.start = {.x = -2, .y = 2}, .end = {.x = 22, .y = 2}}));
    ASSERT_TRUE(scene.add(root, fungl::Line{.start = {.x = -2, .y = 4}, .end = {.x = 22, .y = 4}, .units = fungl::StrokeUnits::Pixels}));
    constexpr fungl::Viewport pane{.position = {.x = 4, .y = 4}, .size = {.width = 40, .height = 24}};
    constexpr fungl::Camera camera{.position = fungl::Point{.x = 10, .y = 6}, .zoom = 2};
    target->draw(scene, {.viewport = pane, .camera = camera, .edges = fungl::EdgeMode::Smooth});
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;

    // The model doubles Y and the camera doubles both axes. The two centers land at y = 12 and 20.
    EXPECT_EQ(PixelAt(*image, 24, 9).r, 0);
    EXPECT_EQ(PixelAt(*image, 24, 10).r, 255);
    EXPECT_EQ(PixelAt(*image, 24, 13).r, 255);
    EXPECT_EQ(PixelAt(*image, 24, 14).r, 0);
    EXPECT_EQ(PixelAt(*image, 24, 18).r, 0);
    EXPECT_NEAR(PixelAt(*image, 4, 19).r, 128, 1);
    EXPECT_NEAR(PixelAt(*image, 43, 20).r, 128, 1);
    EXPECT_EQ(PixelAt(*image, 24, 21).r, 0);
    EXPECT_EQ(PixelAt(*image, 3, 19).r, 0);
    EXPECT_EQ(PixelAt(*image, 44, 20).r, 0);
}

GPU_TEST(LineRendering, KeepsFlattenedRoundCapsWithinTheSubpixelStroke)
{
    constexpr fungl::Size size{.width = 64, .height = 2};
    constexpr fungl::Line line{
        .start = {.x = 2, .y = 5}, .end = {.x = 4, .y = 5}, .thickness = 2, .cap = fungl::LineCap::Round, .edges = fungl::EdgeMode::Smooth};
    constexpr fungl::Transform2D stretch{.xx = 10, .yy = 0.1F};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    target->draw(line, {.transform = stretch});
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;

    // The body covers 20% of row zero. Neither tip can cover more.
    EXPECT_NEAR(PixelAt(*image, 30, 0).r, 51, 1);

    for (const int x : {15, 44})
    {
        const auto pixel = PixelAt(*image, x, 0);
        EXPECT_GT(pixel.r, 0);
        EXPECT_LE(pixel.r, 52);
    }
}

GPU_TEST(LineRendering, DistinguishesFlatSquareAndRoundCapsAtBothEnds)
{
    constexpr fungl::Size size{.width = 32, .height = 48};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Line line{.start = {.x = 8, .y = 6}, .end = {.x = 24, .y = 6}, .thickness = 8, .edges = fungl::EdgeMode::Smooth};
    constexpr float spacing = 12;
    target->draw(line);
    auto extended = line;
    extended.cap = fungl::LineCap::Square;
    target->draw(extended, {.transform = {.ty = spacing}});
    extended.cap = fungl::LineCap::Round;
    target->draw(extended, {.transform = {.ty = 2 * spacing}});
    extended.units = fungl::StrokeUnits::Pixels;
    extended.edges = fungl::EdgeMode::Hard;
    target->draw(extended, {.transform = {.yy = 2, .ty = (3 * spacing) - line.start.y}});
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;
    EXPECT_EQ(PixelAt(*image, 8, 6).r, 255);
    EXPECT_EQ(PixelAt(*image, 16, 37).r, 0);

    for (const int x : {5, 26})
    {
        EXPECT_EQ(PixelAt(*image, x, 6).r, 0);
        EXPECT_EQ(PixelAt(*image, x, 18).r, 255);
        EXPECT_EQ(PixelAt(*image, x, 30).r, 255);
    }

    for (const int x : {4, 27})
    {
        EXPECT_EQ(PixelAt(*image, x, 14).r, 255);
        EXPECT_EQ(PixelAt(*image, x, 26).r, 0);
        EXPECT_EQ(PixelAt(*image, x, 38).r, 0);
        EXPECT_EQ(PixelAt(*image, x, 42).r, 255);
    }
}

GPU_TEST(LineRendering, BlendsSubpixelDiagonalsBetweenFillTrianglesInPainterOrder)
{
    constexpr fungl::Size size{.width = 16, .height = 16};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Triangle background{fungl::Point{}, {.x = 32}, {.y = 32}, {.b = 1}};
    constexpr fungl::Triangle foreground{{.x = 8, .y = 8}, {.x = 16, .y = 8}, {.x = 8, .y = 16}, {.g = 1}};
    target->draw(background);
    constexpr fungl::Line diagonal{.start = {.x = 2, .y = 2},
                                   .end = {.x = 14, .y = 14},
                                   .thickness = std::numbers::sqrt2_v<float> / 2,
                                   .color = {.r = 1},
                                   .edges = fungl::EdgeMode::Smooth};
    target->draw(diagonal);
    auto second = diagonal;
    second.start.y += 4;
    second.end.y += 4;
    target->draw(second);
    target->draw(foreground);
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;

    // The strip |x - y| <= 0.5 covers 3/4 of each diagonal pixel and 1/8 of either neighbor.
    EXPECT_NEAR(PixelAt(*image, 6, 6).r, 191, 2);
    EXPECT_NEAR(PixelAt(*image, 6, 6).b, 64, 2);
    EXPECT_NEAR(PixelAt(*image, 6, 5).r, 32, 2);
    EXPECT_NEAR(PixelAt(*image, 6, 7).r, 32, 2);
    EXPECT_NEAR(PixelAt(*image, 6, 10).r, 191, 2);
    EXPECT_EQ(PixelAt(*image, 10, 10).g, 255);
}
