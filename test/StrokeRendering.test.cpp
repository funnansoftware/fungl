#include "Test.h"

import std;
import fungl;
import fungl.scene;
import fungl.vector;

namespace
{
    namespace fv = fungl::vector;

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

    constexpr float Opacity = 0.5F;
    constexpr float Shift = 0.25F;

    // A one-pixel stroke covers hypot(1, slope) pixels vertically along its
    // tangent. Check the area and coverage-weighted center in each column.
    auto CheckColumns(const fungl::Image& image, int scale, const auto& profile) -> void
    {
        constexpr int halfSpan = 6;
        constexpr double pixelCenter = 0.5;
        constexpr double alpha = 255 * Opacity;
        constexpr double tolerance = 0.08;
        const auto size = image.size();
        // Omit the columns cut by the flat caps or viewport. At high zoom
        // the cubic runs off the top and bottom of the target.
        const int first = std::max(0, (size.width / 2) - (halfSpan * scale) + 1);
        constexpr double margin = 3;
        int checked{};

        for (const int column : std::views::iota(first, size.width - first))
        {
            SCOPED_TRACE(column);
            const auto [height, slope] = profile((column + pixelCenter - (size.width / 2.0)) / scale);
            const auto expected = (size.height / 2.0) + Shift + (scale * height);

            if (expected < margin || expected > size.height - margin)
            {
                continue;
            }

            double area{};
            double moment{};

            for (const int row : std::views::iota(0, size.height))
            {
                const double coverage = PixelAt(image, column, row).a / alpha;
                area += coverage;
                moment += coverage * (row + pixelCenter);
            }

            // Allow for curvature within a pixel and 8-bit quantization.
            ASSERT_NEAR(area, std::hypot(1.0, slope), tolerance);
            ASSERT_NEAR(moment / area, expected, tolerance);
            ++checked;
        }

        EXPECT_GT(checked, 0);
    }

    // Equally spaced control points in x give an independent reference
    // from y(x) and its derivative, without using the renderer's path math.
    auto CheckBezierZoom(const fv::Path& path, const auto& profile) -> void
    {
        constexpr fungl::Size size{.width = 400, .height = 160};
        auto target = fungl::RenderTexture::create(size);
        ASSERT_TRUE(target) << target.error().message;
        const auto stroke = fv::Stroke::create(path, {.color = {.r = 1, .a = Opacity}, .units = fungl::StrokeUnits::Pixels});
        ASSERT_TRUE(stroke) << stroke.error().message;
        fungl::scene::Scene scene;
        ASSERT_TRUE(scene.add(scene.root(), *stroke));
        constexpr std::array zoomLevels{1, 8, 32, 128};

        for (const int scale : zoomLevels)
        {
            SCOPED_TRACE(scale);
            const auto zoom = static_cast<float>(scale);
            const fungl::Camera camera{.position = fungl::Point{.y = -Shift / zoom}, .zoom = zoom};
            target->clear({.a = 0});
            target->draw(scene, {.camera = camera, .edges = fungl::EdgeMode::Smooth});
            const auto image = Capture(*target);
            ASSERT_TRUE(image) << image.error().message;
            ASSERT_EQ(image->size(), size);

            CheckColumns(*image, scale, profile);
        }
    }
}

GPU_TEST(StrokeRendering, TracksAOnePixelQuadraticBezierUnderZoom)
{
    constexpr fungl::Point first{.x = -6, .y = 2.25F};
    constexpr fungl::Point control{.y = -first.y};
    constexpr fungl::Point last{.x = 6, .y = first.y};
    fv::Path path;
    path.moveTo(first).quadraticTo(control, last);
    CheckBezierZoom(path,
                    [](double x)
                    {
                        constexpr double divisor = 16;
                        return std::pair{x * x / divisor, 2 * x / divisor};
                    });
}

GPU_TEST(StrokeRendering, TracksBothSidesOfACubicBezierInflectionUnderZoom)
{
    constexpr fungl::Point first{.x = -6};
    constexpr fungl::Point control{.x = -2, .y = 4};
    fv::Path path;
    path.moveTo(first).cubicTo(control, -control, -first);
    CheckBezierZoom(path,
                    [](double x)
                    {
                        constexpr double divisor = 72;
                        constexpr double centerSlope = -0.5;
                        return std::pair{(x * x * x / divisor) + (centerSlope * x), (3 * x * x / divisor) + centerSlope};
                    });
}

GPU_TEST(StrokeRendering, WrapsSignedOffsetsAndRestartsOnlyAtANewContour)
{
    constexpr fungl::Size size{.width = 36, .height = 16};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Point start{.x = 4, .y = 4};
    constexpr fungl::Point split{.x = 13, .y = start.y};
    constexpr fungl::Point end{.x = 31, .y = start.y};
    constexpr fungl::Point shift{.y = 6};
    fv::Path path;
    path.moveTo(start).lineTo(split).lineTo(end);
    path.moveTo(start + shift).lineTo(end + shift);
    constexpr int dash = 6;
    constexpr int gap = 4;
    constexpr int period = dash + gap;
    constexpr std::array offsets{2, -2, 22, -22};

    for (const int offset : offsets)
    {
        SCOPED_TRACE(offset);
        const auto stroke = fv::Stroke::create(path, {.thickness = 2,
                                                      .edges = fungl::EdgeMode::Hard,
                                                      .dashes = {static_cast<float>(dash), static_cast<float>(gap)},
                                                      .dashOffset = static_cast<float>(offset)});
        ASSERT_TRUE(stroke) << stroke.error().message;
        target->clear({.a = 0});
        target->draw(*stroke);
        const auto image = Capture(*target);
        ASSERT_TRUE(image) << image.error().message;

        for (const int x : std::views::iota(static_cast<int>(start.x), static_cast<int>(end.x)))
        {
            SCOPED_TRACE(x);
            const int phase = (x - static_cast<int>(start.x) + offset) % period;
            const bool painted = (phase + period) % period < dash;
            EXPECT_EQ(PixelAt(*image, x, 4).a, painted ? 255 : 0);
            EXPECT_EQ(PixelAt(*image, x, 10).a, painted ? 255 : 0);
        }
    }
}

GPU_TEST(StrokeRendering, AppliesSmoothCapsAtBothSidesOfAnInternalGap)
{
    constexpr fungl::Size size{.width = 48, .height = 16};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Point start{.x = 8.25F, .y = 8};
    constexpr fungl::Point end{.x = 40, .y = start.y};
    fv::Path path;
    path.moveTo(start).lineTo(end);
    using enum fungl::LineCap;

    for (const auto cap : {Flat, Square, Round})
    {
        SCOPED_TRACE(static_cast<int>(cap));
        const auto stroke = fv::Stroke::create(path, {.thickness = 8, .cap = cap, .edges = fungl::EdgeMode::Smooth, .dashes = {8, 12}});
        ASSERT_TRUE(stroke) << stroke.error().message;
        target->clear({.a = 0});
        target->draw(*stroke);
        const auto image = Capture(*target);
        ASSERT_TRUE(image) << image.error().message;

        // The first dash ends at 16.25 and the second starts at 28.25.
        EXPECT_NEAR(PixelAt(*image, 16, 8).a, cap == Flat ? 64 : 255, 1);
        EXPECT_NEAR(PixelAt(*image, 28, 8).a, cap == Flat ? 191 : 255, 1);
        EXPECT_EQ(PixelAt(*image, 18, 8).a, cap == Flat ? 0 : 255);
        EXPECT_EQ(PixelAt(*image, 25, 8).a, cap == Flat ? 0 : 255);
        EXPECT_EQ(PixelAt(*image, 19, 4).a, cap == Square ? 255 : 0);
        EXPECT_EQ(PixelAt(*image, 22, 8).a, 0);
    }
}

GPU_TEST(StrokeRendering, JoinsTranslucentDashesOnceAcrossCornersAndTheClosingSeam)
{
    constexpr fungl::Size size{.width = 36, .height = 32};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Point a{.x = 8, .y = 8};
    constexpr fungl::Point b{.x = 28, .y = 8};
    constexpr fungl::Point c{.x = 28, .y = 24};
    constexpr fungl::Point d{.x = 8, .y = 24};
    fv::Path path;
    path.moveTo(a).lineTo(b).lineTo(c).lineTo(d).close();

    // Four periods fit the perimeter. The dash at the seam starts four
    // units before the close and continues eight units along the top.
    constexpr int radius = 3;
    const auto stroke =
        fv::Stroke::create(path, {.thickness = static_cast<float>(2 * radius), .color = {.r = 1, .a = 0.5F}, .dashes = {12, 6}, .dashOffset = 4});
    ASSERT_TRUE(stroke) << stroke.error().message;
    target->clear({.a = 0});
    target->draw(*stroke, {.edges = fungl::EdgeMode::Smooth});
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;

    for (const auto corner : {a, b, c, d})
    {
        const int x = static_cast<int>(corner.x);
        const int y = static_cast<int>(corner.y);

        for (const int row : std::views::iota(y - radius, y + radius))
        {
            for (const int column : std::views::iota(x - radius, x + radius))
            {
                ASSERT_NEAR(PixelAt(*image, column, row).a, 128, 1) << column << ", " << row;
            }
        }
    }

    EXPECT_EQ(PixelAt(*image, 18, 8).a, 0);
    EXPECT_EQ(PixelAt(*image, 28, 17).a, 0);
    EXPECT_EQ(PixelAt(*image, 17, 24).a, 0);
    EXPECT_EQ(PixelAt(*image, 8, 15).a, 0);
}

GPU_TEST(StrokeRendering, ZoomsRetainedDashLengthsWhileKeepingPixelWidth)
{
    constexpr fungl::Size size{.width = 96, .height = 24};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr int dash = 3;
    constexpr int extent = 3 * dash;
    fv::Path path;
    path.moveTo({.x = -static_cast<float>(extent)}).lineTo({.x = static_cast<float>(extent)});
    const auto stroke = fv::Stroke::create(
        path, {.thickness = 2, .units = fungl::StrokeUnits::Pixels, .dashes = {static_cast<float>(dash), static_cast<float>(dash)}});
    ASSERT_TRUE(stroke) << stroke.error().message;
    fungl::RenderList list;
    const auto id = list.add(*stroke);
    ASSERT_TRUE(list.setTransform(id, {.tx = 1, .ty = 1}));

    for (const int scale : {1, 4})
    {
        SCOPED_TRACE(scale);
        const fungl::Camera camera{.position = fungl::Point{}, .zoom = static_cast<float>(scale)};
        target->clear({.a = 0});
        target->draw(list, {.camera = camera, .edges = fungl::EdgeMode::Smooth});
        const auto image = Capture(*target);
        ASSERT_TRUE(image) << image.error().message;
        const int first = (size.width / 2) + ((1 - extent) * scale);
        const int row = (size.height / 2) + scale;
        const int length = dash * scale;

        for (const int dx : std::views::iota(0, 2 * extent * scale))
        {
            SCOPED_TRACE(dx);
            const bool painted = dx % (2 * length) < length;
            EXPECT_EQ(PixelAt(*image, first + dx, row - 2).a, 0);
            EXPECT_EQ(PixelAt(*image, first + dx, row - 1).a, painted ? 255 : 0);
            EXPECT_EQ(PixelAt(*image, first + dx, row).a, painted ? 255 : 0);
            EXPECT_EQ(PixelAt(*image, first + dx, row + 1).a, 0);
        }
    }
}

GPU_TEST(StrokeRendering, PositionsDashCapsByArcLengthAcrossLinesAndBezierSpans)
{
    constexpr fungl::Size size{.width = 48, .height = 24};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;

    // Each path begins with a unit line. End the second dash at the origin,
    // where the tangent is horizontal and a flat cap cuts a pixel vertically.
    const auto checkCap = [](const fungl::Image& image)
    {
        const int x = image.size().width / 2;
        const int y = image.size().height / 2;
        EXPECT_EQ(PixelAt(image, x - 1, y).a, 255);
        EXPECT_NEAR(PixelAt(image, x, y).a, 64, 6);
        EXPECT_EQ(PixelAt(image, x + 1, y).a, 0);
    };
    const auto check = [&](const fv::Path& path, double lengthToOrigin)
    {
        SCOPED_TRACE(lengthToOrigin);
        const auto interval = static_cast<float>((1 + lengthToOrigin) / 3);
        const auto stroke = fv::Stroke::create(
            path, {.thickness = 3, .units = fungl::StrokeUnits::Pixels, .edges = fungl::EdgeMode::Smooth, .dashes = {interval, interval}});
        ASSERT_TRUE(stroke) << stroke.error().message;
        constexpr std::array zoomLevels{8.0F, 64.0F};

        for (const float zoom : zoomLevels)
        {
            SCOPED_TRACE(zoom);
            const fungl::Camera camera{.position = fungl::Point{.x = -Shift / zoom}, .zoom = zoom};
            target->clear({.a = 0});
            target->draw(*stroke, {.camera = camera});
            const auto image = Capture(*target);
            ASSERT_TRUE(image) << image.error().message;
            checkCap(*image);
        }
    };

    // The parabola y = x²/16 reaches the origin at t = 2/3. Integrate
    // sqrt(1 + (x/8)²) from -8 to 0 independently of the stroke subdivision.
    fv::Path quadratic;
    constexpr fungl::Point start{.x = -8, .y = 4};
    constexpr fungl::Point control{.x = -2, .y = -2};
    constexpr fungl::Point end{.x = 4, .y = 1};
    constexpr fungl::Point lead{.y = 1};
    quadratic.moveTo(start + lead).lineTo(start).quadraticTo(control, end);
    check(quadratic, 4 * (std::numbers::sqrt2 + std::asinh(1.0)));

    // With u = 3t - 1 the cubic is (3u - u³, 3u²). Its speed 3(1 + u²)
    // integrates to 4 from u = -1 to the origin at t = 1/3.
    fv::Path cubic;
    constexpr fungl::Point from{.x = -2, .y = 3};
    constexpr fungl::Point first{.x = -2, .y = -3};
    constexpr fungl::Point second{.x = 7};
    constexpr fungl::Point to{.x = -2, .y = 12};
    cubic.moveTo(from + lead).lineTo(from).cubicTo(first, second, to);
    check(cubic, 4);
}

GPU_TEST(StrokeRendering, ScalesLocalWidthAcrossTangentLineAndBezierJoins)
{
    constexpr fungl::Size size{.width = 64, .height = 48};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Point first{.x = -6, .y = 4};
    constexpr fungl::Point joint{.x = -4, .y = 2};
    constexpr fungl::Point control{.x = -2};
    constexpr fungl::Point handle{.x = 4, .y = 3};
    constexpr fungl::Point last{.x = 6, .y = 3};
    fv::Path path;
    path.moveTo(first).lineTo(joint).quadraticTo(control, {}).cubicTo(-control, handle, last);
    const auto stroke = fv::Stroke::create(path, {.color = {.r = 1, .a = 0.5F}, .edges = fungl::EdgeMode::Smooth});
    ASSERT_TRUE(stroke) << stroke.error().message;
    constexpr fungl::Camera camera{.position = fungl::Point{.x = -0.125F, .y = -0.0625F}, .zoom = 4};
    target->clear({.a = 0});
    target->draw(*stroke, {.camera = camera});
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;

    // The shared horizontal tangent at (32.5, 24.25) sits between edges
    // four pixels apart. Neither join should blend the translucent stroke twice.
    EXPECT_NEAR(PixelAt(*image, 16, 32).a, 128, 1);
    EXPECT_NEAR(PixelAt(*image, 32, 24).a, 128, 1);
    EXPECT_NEAR(PixelAt(*image, 32, 22).a, 96, 4);
    EXPECT_NEAR(PixelAt(*image, 32, 26).a, 32, 4);
    // The flat cap at (56.5, 36.25) cuts the final pixel in half.
    EXPECT_NEAR(PixelAt(*image, 56, 36).a, 64, 3);
    EXPECT_EQ(PixelAt(*image, 57, 36).a, 0);
}

GPU_TEST(StrokeRendering, ClosesAReflectedCubicAtItsStartAndBlendsTheTurnOnce)
{
    constexpr fungl::Size size{.width = 64, .height = 64};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    fv::Path path;
    constexpr fungl::Point first{.x = 4, .y = -4};
    constexpr fungl::Point second{.x = 4, .y = 4};
    path.moveTo({}).cubicTo(first, second, {}).close();
    constexpr fv::StrokeStyle style{.thickness = 6,
                                    .color = {.g = 1, .a = 0.5F},
                                    .join = fv::LineJoin::Round,
                                    .units = fungl::StrokeUnits::Pixels,
                                    .edges = fungl::EdgeMode::Smooth};
    const auto loop = fv::Stroke::create(path, style);
    ASSERT_TRUE(loop) << loop.error().message;
    constexpr fungl::Transform2D stretch{.xx = -12, .yy = 18, .tx = 53.5F, .ty = 32.5F};
    target->clear({.a = 0});
    target->draw(*loop, {.transform = stretch});
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;

    // The tip at (53.5, 32.5) closes with a round join. At t = 1/2 the
    // curve turns back at (17.5, 32.5) with a vertical tangent.
    EXPECT_NEAR(PixelAt(*image, 55, 32).a, 128, 1);
    EXPECT_NEAR(PixelAt(*image, 53, 32).a, 128, 1);
    EXPECT_EQ(PixelAt(*image, 32, 32).a, 0);
    EXPECT_NEAR(PixelAt(*image, 17, 32).a, 128, 1);
    EXPECT_NEAR(PixelAt(*image, 14, 32).a, 64, 2);
}

GPU_TEST(StrokeRendering, PreservesFractionalCapsWhenAControlCoincidesWithTheEndpoint)
{
    constexpr fungl::Size size{.width = 96, .height = 24};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Point start{.x = 8.25F, .y = 8.5F};
    constexpr fungl::Point end{.x = 24, .y = start.y};
    constexpr fungl::Point first{.x = 40.25F, .y = start.y};
    constexpr fungl::Point last{.x = 87.75F, .y = start.y};
    constexpr fungl::Point offset{.x = 16, .y = 8};
    fv::Path path;
    path.moveTo(start).quadraticTo(start, end);
    path.moveTo(first).cubicTo(first, {.x = first.x + offset.x, .y = first.y}, first + offset);
    path.moveTo({.x = last.x - offset.x, .y = last.y + offset.y}).cubicTo({.x = last.x - offset.x, .y = last.y}, last, last);
    const auto stroke = fv::Stroke::create(path, {.edges = fungl::EdgeMode::Smooth});
    ASSERT_TRUE(stroke) << stroke.error().message;
    target->clear({.a = 0});
    target->draw(*stroke);
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;
    EXPECT_NEAR(PixelAt(*image, 8, 8).a, 191, 1);
    EXPECT_NEAR(PixelAt(*image, 40, 8).a, 191, 3);
    EXPECT_NEAR(PixelAt(*image, 87, 8).a, 191, 3);
}

GPU_TEST(StrokeRendering, KeepsBothArmsOfAStretchedPixelWidthCurve)
{
    constexpr fungl::Size size{.width = 168, .height = 116};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Point control{.x = -10, .y = 55};
    constexpr fungl::Point last{.x = 25, .y = 100};
    fv::Path path;
    path.moveTo({}).quadraticTo(control, last);
    constexpr fv::StrokeStyle style{.thickness = 3, .units = fungl::StrokeUnits::Pixels, .edges = fungl::EdgeMode::Smooth};
    const auto stroke = fv::Stroke::create(path, style);
    ASSERT_TRUE(stroke) << stroke.error().message;
    constexpr fungl::Transform2D stretch{.xx = 6, .tx = 10, .ty = 8};
    target->clear({.a = 0});
    target->draw(*stroke, {.transform = stretch});
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;

    // At t = 0.9 the curve passes behind the starting cap's plane.
    // Its center is (120.7, 98.9), still three pixels wide.
    EXPECT_EQ(PixelAt(*image, 17, 60).a, 255);
    EXPECT_EQ(PixelAt(*image, 120, 98).a, 255);
    EXPECT_EQ(PixelAt(*image, 120, 106).a, 0);
}

GPU_TEST(StrokeRendering, BlendsClosedCornersOnceAndBevelsOverLimitMiters)
{
    constexpr fungl::Size size{.width = 48, .height = 48};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Point first{.x = 12, .y = 12};
    constexpr fungl::Point opposite{.x = 36, .y = 36};
    fv::Path path;
    path.moveTo(first).lineTo({.x = opposite.x, .y = first.y}).lineTo(opposite).lineTo({.x = first.x, .y = opposite.y}).close();
    constexpr float lowLimit = 1.25F;
    constexpr float thickness = 16;
    using enum fv::LineJoin;

    for (const auto& [join, limit] : {std::pair{Miter, 2.0F}, std::pair{Miter, lowLimit}, std::pair{Bevel, 2.0F}, std::pair{Round, 2.0F}})
    {
        SCOPED_TRACE(static_cast<int>(join));
        SCOPED_TRACE(limit);
        const auto stroke = fv::Stroke::create(
            path, {.thickness = thickness, .color = {.r = 1, .a = 0.5F}, .join = join, .miterLimit = limit, .edges = fungl::EdgeMode::Smooth});
        ASSERT_TRUE(stroke) << stroke.error().message;
        target->clear({.a = 0});
        target->draw(*stroke, {.edges = fungl::EdgeMode::Hard});
        const auto image = Capture(*target);
        ASSERT_TRUE(image) << image.error().message;

        // At a right angle the miter ratio is sqrt(2). The bevel cuts the
        // pixel at (8, 7) in half, while the round join covers it entirely.
        const bool bevel = join == Bevel || limit == lowLimit;
        EXPECT_NEAR(PixelAt(*image, 8, 7).a, bevel ? 64 : 128, 2);
        EXPECT_NEAR(PixelAt(*image, 7, 7).a, bevel ? 0 : 128, 2);
        EXPECT_NEAR(PixelAt(*image, 5, 5).a, join == Miter && !bevel ? 128 : 0, 2);
        EXPECT_EQ(PixelAt(*image, 24, 24).a, 0);

        // Pixel centers on the join bisector belong to exactly one segment,
        // including the seam between the last segment and the first.
        constexpr int start = 9;
        constexpr int end = 19;

        for (const int i : std::views::iota(start, end))
        {
            SCOPED_TRACE(i);
            EXPECT_NEAR(PixelAt(*image, i, i).a, 128, 1);
            EXPECT_NEAR(PixelAt(*image, size.width - 1 - i, i).a, 128, 1);
        }
    }
}

GPU_TEST(StrokeRendering, ExtendsOnlyTheOpenEndsWithTheSelectedCap)
{
    constexpr fungl::Size size{.width = 32, .height = 32};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Point from{.x = 8, .y = 12};
    constexpr fungl::Point to{.x = 24, .y = 28};
    constexpr float thickness = 8;
    fv::Path path;
    path.moveTo(from).lineTo({.x = to.x, .y = from.y}).lineTo(to);
    using enum fungl::LineCap;

    for (const auto cap : {Flat, Square, Round})
    {
        SCOPED_TRACE(static_cast<int>(cap));
        const auto stroke = fv::Stroke::create(path, {.thickness = thickness, .cap = cap, .join = fv::LineJoin::Bevel});
        ASSERT_TRUE(stroke) << stroke.error().message;
        target->clear();
        target->draw(*stroke);
        const auto image = Capture(*target);
        ASSERT_TRUE(image) << image.error().message;
        EXPECT_EQ(PixelAt(*image, 5, 12).r, cap == Flat ? 0 : 255);
        EXPECT_EQ(PixelAt(*image, 24, 30).r, cap == Flat ? 0 : 255);
        EXPECT_EQ(PixelAt(*image, 4, 8).r, cap == Square ? 255 : 0);
        EXPECT_EQ(PixelAt(*image, 27, 31).r, cap == Square ? 255 : 0);
        EXPECT_EQ(PixelAt(*image, 24, 11).r, 255);
        EXPECT_EQ(PixelAt(*image, 26, 9).r, 0);
    }
}

GPU_TEST(StrokeRendering, ReplaysDisconnectedContoursWithIndependentColorsAndEdgeModes)
{
    constexpr fungl::Size size{.width = 16, .height = 32};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Point from{.x = 2, .y = 2.25F};
    constexpr fungl::Point split{.x = 8.5F, .y = from.y};
    constexpr fungl::Point to{.x = 14, .y = 6.25F};
    fv::Path path;
    path.moveTo(from).lineTo(split).lineTo({.x = to.x, .y = from.y});
    path.moveTo({.x = from.x, .y = to.y}).lineTo(to);
    const auto stroke = fv::Stroke::create(path, {.color = {.r = 1}});
    ASSERT_TRUE(stroke) << stroke.error().message;
    fungl::RenderList list;
    const auto id = list.add(*stroke);
    constexpr float spacing = 8;
    const fungl::RenderScope smooth{*target, {.edges = fungl::EdgeMode::Smooth}};
    target->draw(list);
    target->draw(list, {.transform = {.ty = spacing}, .edges = fungl::EdgeMode::Hard});
    auto copy = *stroke;
    copy.color = {.g = 1};
    ASSERT_TRUE(list.update(id, copy));
    constexpr float quarterTurn = 90;
    constexpr auto move = fungl::Transform2D::translation({.x = 16, .y = 16});
    ASSERT_TRUE(list.setTransform(id, move * fungl::Transform2D::rotation(quarterTurn)));
    target->draw(list);
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;

    // Each one-pixel stroke covers 1/4 of one row and 3/4 of the next.
    // The rotated copy splits the same coverage between adjacent columns.
    EXPECT_NEAR(PixelAt(*image, 8, 1).r, 64, 1);
    EXPECT_NEAR(PixelAt(*image, 8, 2).r, 191, 1);
    EXPECT_EQ(PixelAt(*image, 8, 4).r, 0);
    EXPECT_NEAR(PixelAt(*image, 8, 6).r, 191, 1);
    EXPECT_EQ(PixelAt(*image, 8, 9).r, 0);
    EXPECT_EQ(PixelAt(*image, 8, 10).r, 255);
    EXPECT_NEAR(PixelAt(*image, 13, 24).g, 191, 1);
    EXPECT_NEAR(PixelAt(*image, 14, 24).g, 64, 1);
    EXPECT_NEAR(PixelAt(*image, 9, 24).g, 191, 1);
}

GPU_TEST(StrokeRendering, MeasuresWidthAndMiterLimitInTheSelectedSpace)
{
    constexpr fungl::Size size{.width = 64, .height = 48};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Point left{.x = -5, .y = 5};
    constexpr fungl::Point right{.x = 5, .y = 5};
    fv::Path path;
    path.moveTo(left).lineTo({}).lineTo(right);
    constexpr fv::StrokeStyle style{.thickness = 4, .join = fv::LineJoin::Miter, .miterLimit = 2};
    const auto local = fv::Stroke::create(path, style);
    ASSERT_TRUE(local) << local.error().message;
    auto fixed = style;
    fixed.units = fungl::StrokeUnits::Pixels;
    const auto pixels = fv::Stroke::create(path, fixed);
    ASSERT_TRUE(pixels) << pixels.error().message;
    fungl::scene::Scene scene;
    const auto a = scene.add(scene.root(), *local);
    ASSERT_TRUE(a) << a.error().message;
    const auto b = scene.add(scene.root(), *pixels);
    ASSERT_TRUE(b) << b.error().message;
    constexpr float offset = 8;
    ASSERT_TRUE(scene.setTransform(*a, {.yy = 2, .tx = -offset}));
    ASSERT_TRUE(scene.setTransform(*b, {.yy = 2, .tx = offset}));
    constexpr fungl::Camera camera{.position = fungl::Point{}, .zoom = 2};
    target->draw(scene, {.camera = camera, .edges = fungl::EdgeMode::Smooth});
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;

    // The two tips land at (16,24) and (48,24). The stretch changes the
    // miter ratio from sqrt(2) to sqrt(5), so only the pixel join bevels.
    EXPECT_EQ(PixelAt(*image, 15, 15).r, 255);
    EXPECT_EQ(PixelAt(*image, 47, 22).r, 0);
    EXPECT_EQ(PixelAt(*image, 47, 24).r, 255);
    EXPECT_EQ(PixelAt(*image, 24, 34).r, 255);
    EXPECT_EQ(PixelAt(*image, 56, 34).r, 0);
    EXPECT_EQ(PixelAt(*image, 53, 34).r, 255);
}

GPU_TEST(StrokeRendering, PreservesCoverageAtRoundEndsAndReversedCollinearSplits)
{
    constexpr fungl::Size size{.width = 32, .height = 20};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Point start{.x = 24, .y = 5};
    constexpr fungl::Point split{.x = 16.5F, .y = start.y};
    constexpr fungl::Point end{.x = 7.625F, .y = start.y};
    constexpr fv::StrokeStyle style{.thickness = 3, .color = {.r = 1, .a = 0.5F}, .cap = fungl::LineCap::Round};
    fv::Path path;
    const auto stroke = fv::Stroke::create(path.moveTo(start).lineTo(split).lineTo(end), style);
    ASSERT_TRUE(stroke) << stroke.error().message;
    target->clear({.a = 0});
    target->draw(*stroke, {.edges = fungl::EdgeMode::Smooth});
    constexpr float spacing = 10;
    target->draw(*stroke, {.transform = {.ty = spacing}});
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;

    // The cap is nearly tangent to the side at (7.5, 3.5). Both boundaries
    // cut away the same half of the pixel, so coverage stays close to 50%.
    EXPECT_NEAR(PixelAt(*image, 7, 3).a, 64, 2);
    EXPECT_NEAR(PixelAt(*image, 16, 5).a, 128, 1);
    EXPECT_NEAR(PixelAt(*image, 16, 15).a, 128, 1);
}

GPU_TEST(StrokeRendering, KeepsLongPathsIntactAcrossRetainedPagesAndTransformEdits)
{
    constexpr fungl::Size size{.width = 80, .height = 12};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Point start{.x = 3.5F, .y = 2.5F};
    constexpr int count = 70;
    fv::Path path;
    path.moveTo(start);

    for (const int i : std::views::iota(1, count + 1))
    {
        path.lineTo({.x = start.x + static_cast<float>(i), .y = start.y});
    }

    const auto stroke = fv::Stroke::create(path, {.color = {.r = 1}});
    ASSERT_TRUE(stroke) << stroke.error().message;
    fungl::scene::Scene scene;
    // An odd number of preceding triangles puts a page break inside a segment.
    constexpr fungl::Triangle marker{fungl::Point{}, {.x = 2}, {.y = 2}, {.b = 1}};
    ASSERT_TRUE(scene.add(scene.root(), marker));
    const auto id = scene.add(scene.root(), *stroke);
    ASSERT_TRUE(id) << id.error().message;
    const auto bounds = scene.localBounds(*id);
    ASSERT_TRUE(bounds) << bounds.error().message;
    EXPECT_TRUE(bounds->contains(start));
    EXPECT_TRUE(bounds->contains({.x = start.x + count, .y = start.y}));
    target->draw(scene);
    auto copy = *stroke;
    copy.color = {.g = 1};
    ASSERT_TRUE(scene.update(*id, copy));
    ASSERT_TRUE(scene.setTransform(*id, {.ty = 6}));
    target->draw(scene);
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;

    for (const int x : std::views::iota(4, count + 3))
    {
        SCOPED_TRACE(x);
        EXPECT_EQ(PixelAt(*image, x, 2).r, 255);
        EXPECT_EQ(PixelAt(*image, x, 8).g, 255);
    }
}
