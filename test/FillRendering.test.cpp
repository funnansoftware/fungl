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

    auto AddBox(fv::Path& path, fungl::Point first, fungl::Point opposite) -> void
    {
        path.moveTo(first).lineTo({.x = opposite.x, .y = first.y}).lineTo(opposite).lineTo({.x = first.x, .y = opposite.y}).close();
    }

    [[nodiscard]] auto FillRow(std::string_view pattern, float y) -> std::expected<fv::Fill, fungl::Error>
    {
        fv::Path path;

        for (auto&& [column, mark] : std::views::zip(std::views::iota(0UZ), pattern))
        {
            if (mark == '#')
            {
                const auto x = static_cast<float>(column);
                AddBox(path, {.x = x, .y = y}, {.x = x + 1, .y = y + 1});
            }
        }

        return fv::Fill::create(path, {.edges = fungl::EdgeMode::Hard});
    }

    auto CheckRow(const fungl::Image& image, std::string_view pattern, int y) -> void
    {
        constexpr fungl::Pixel white{.r = 255, .g = 255, .b = 255};
        ASSERT_EQ(std::ssize(pattern), image.size().width);

        for (auto&& [x, mark] : std::views::zip(std::views::iota(0), pattern))
        {
            EXPECT_EQ(PixelAt(image, x, y), mark == '#' ? white : fungl::Pixel{}) << x << ", " << y;
        }
    }

    auto CheckStripes(const fungl::Image& image) -> void
    {
        constexpr fungl::Pixel white{.r = 255, .g = 255, .b = 255};
        constexpr std::array colors{fungl::Pixel{.r = 255},           fungl::Pixel{.g = 255},           fungl::Pixel{.b = 255},
                                    fungl::Pixel{.r = 255, .g = 255}, fungl::Pixel{.g = 255, .b = 255}, fungl::Pixel{.g = 255}};

        for (auto&& [column, color] : std::views::zip(std::views::iota(0), colors))
        {
            EXPECT_EQ(PixelAt(image, 2 * column, 0), white);
            EXPECT_EQ(PixelAt(image, (2 * column) + 1, 0), color);
        }
    }

    constexpr float Shift = 0.25F;

    // Equally spaced control points in x give y = x^2/16 - 4 above the
    // center and y = x^3/72 - x/2 + 4 below. Integrate each graph across
    // a column independently of the renderer's curve subdivision.
    auto CheckColumns(const fungl::Image& image, int scale) -> void
    {
        constexpr int halfSpan = 6;
        constexpr double pixelCenter = 0.5;
        constexpr double offset = 4;
        constexpr double quadraticDivisor = 16;
        constexpr double cubicDivisor = 72;
        constexpr double alpha = 255;
        constexpr double tolerance = 0.1;
        const auto size = image.size();
        const int first = (size.width / 2) - (halfSpan * scale);
        constexpr double unitVariance = 1.0 / 12.0;
        const double variance = unitVariance / scale / scale;

        for (const int column : std::views::iota(first, size.width - first))
        {
            SCOPED_TRACE(column);
            const double x = (column + pixelCenter - (size.width / 2.0)) / scale;
            const double meanSquare = (x * x) + variance;
            const double meanCube = (x * x * x) + (3 * x * variance);
            double upper{};
            double lower{};

            for (const int row : std::views::iota(0, size.height / 2))
            {
                upper += PixelAt(image, column, row).a / alpha;
                lower += PixelAt(image, column, size.height - 1 - row).a / alpha;
            }

            ASSERT_NEAR(upper, (scale * (offset - (meanSquare / quadraticDivisor))) - Shift, tolerance);
            ASSERT_NEAR(lower, (scale * (offset + (meanCube / cubicDivisor) - (x / 2))) + Shift, tolerance);
        }
    }
}

GPU_TEST(FillRendering, BlendsAnOpenConcavePathOnceAcrossItsInteriorAndEdges)
{
    constexpr fungl::Size size{.width = 32, .height = 32};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr std::array points{fungl::Point{.x = 4.25F, .y = 4.25F}, fungl::Point{.x = 28, .y = 4.25F}, fungl::Point{.x = 28, .y = 12},
                                fungl::Point{.x = 18, .y = 22},       fungl::Point{.x = 12, .y = 22},    fungl::Point{.x = 12, .y = 30},
                                fungl::Point{.x = 4.25F, .y = 30}};
    fv::Path path;
    path.moveTo(points.front());

    for (const auto point : std::span{points}.subspan(1))
    {
        path.lineTo(point);
    }

    const auto fill = fv::Fill::create(path, {.color = {.r = 1, .a = 0.5F}, .edges = fungl::EdgeMode::Smooth});
    ASSERT_TRUE(fill) << fill.error().message;
    target->clear({.a = 0});
    target->draw(*fill, {.edges = fungl::EdgeMode::Hard});
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;

    // Pixels cut by x + y = 40 contain half a pixel of the translucent fill.
    constexpr int diagonal = 40;
    constexpr int halfAlpha = 64;
    constexpr int start = 5;
    constexpr int right = 28;
    constexpr int bottom = 22;

    for (const int y : std::views::iota(start, bottom))
    {
        for (const int x : std::views::iota(start, right))
        {
            const int expected = std::clamp(diagonal - x - y, 0, 2) * halfAlpha;
            ASSERT_NEAR(PixelAt(*image, x, y).a, expected, 2) << x << ", " << y;
        }
    }

    EXPECT_NEAR(PixelAt(*image, 10, 4).a, 96, 2);
    EXPECT_NEAR(PixelAt(*image, 4, 9).a, 96, 2);
    EXPECT_NEAR(PixelAt(*image, 10, 25).a, 128, 1);
    EXPECT_EQ(PixelAt(*image, 19, 25).a, 0);
}

GPU_TEST(FillRendering, ResolvesWindingAndOverlapBeforeBlending)
{
    constexpr fungl::Size size{.width = 32, .height = 24};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr std::array boxes{std::pair{fungl::Point{.x = 2, .y = 2}, fungl::Point{.x = 22, .y = 22}},
                               std::pair{fungl::Point{.x = 6.25F, .y = 6}, fungl::Point{.x = 12.25F, .y = 18}},
                               std::pair{fungl::Point{.x = 19, .y = 6}, fungl::Point{.x = 14, .y = 18}},
                               std::pair{fungl::Point{.x = 20, .y = 4}, fungl::Point{.x = 28, .y = 20}}};
    fv::Path path;

    for (const auto& [first, opposite] : boxes)
    {
        AddBox(path, first, opposite);
    }

    for (const auto rule : {fv::FillRule::NonZero, fv::FillRule::EvenOdd})
    {
        const bool nonZero = rule == fv::FillRule::NonZero;
        SCOPED_TRACE(nonZero ? "NonZero" : "EvenOdd");
        const auto fill = fv::Fill::create(path, {.color = {.r = 1, .a = 0.5F}, .rule = rule, .edges = fungl::EdgeMode::Smooth});
        ASSERT_TRUE(fill) << fill.error().message;
        target->clear({.a = 0});
        target->draw(*fill);
        const auto image = Capture(*target);
        ASSERT_TRUE(image) << image.error().message;

        // Only the right inner contour has opposite winding. Even-odd
        // also cuts out the left contour and the overlapping strip.
        EXPECT_NEAR(PixelAt(*image, 3, 10).a, 128, 1);
        EXPECT_NEAR(PixelAt(*image, 6, 10).a, nonZero ? 128 : 32, 2);
        EXPECT_NEAR(PixelAt(*image, 9, 10).a, nonZero ? 128 : 0, 1);
        EXPECT_EQ(PixelAt(*image, 17, 10).a, 0);
        EXPECT_NEAR(PixelAt(*image, 21, 10).a, nonZero ? 128 : 0, 1);
        EXPECT_NEAR(PixelAt(*image, 25, 10).a, 128, 1);
    }
}

GPU_TEST(FillRendering, IncludesPixelCentersOnTheMaskAndRestoresTheRectangularClip)
{
    constexpr fungl::Size size{.width = 15, .height = 11};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Viewport pane{.position = {.x = 2, .y = 1}, .size = {.width = 11, .height = 9}};
    fv::Path path;
    AddBox(path, {}, {.x = static_cast<float>(pane.size.width), .y = static_cast<float>(pane.size.height)});
    const auto fill = fv::Fill::create(path);
    ASSERT_TRUE(fill) << fill.error().message;
    const fungl::RenderScope panel{*target, {.viewport = pane}};

    {
        constexpr fungl::Viewport radar{.size = pane.size, .mask = fungl::CircleMask{.center = {.x = 5.5F, .y = 4.5F}, .radius = 4}};
        const fungl::RenderScope scope{*target, {.viewport = radar}};
        target->draw(*fill);
    }

    // The second draw still has the same scissor and material, but no mask.
    target->draw(*fill, {.transform = {.ty = static_cast<float>(pane.size.height - 1)}});
    const auto frame = Capture(*target);
    ASSERT_TRUE(frame) << frame.error().message;
    constexpr std::array rows{
        "...............", ".......#.......", ".....#####.....", "....#######....", "....#######....", "...#########...",
        "....#######....", "....#######....", ".....#####.....", "..###########..", "...............",
    };
    ASSERT_EQ(std::ssize(rows), frame->size().height);

    for (auto&& [y, row] : std::views::zip(std::views::iota(0), rows))
    {
        CheckRow(*frame, row, y);
    }
}

GPU_TEST(FillRendering, ReplaysInheritedEdgesAndCompositesRecoloredCopiesInOrder)
{
    constexpr fungl::Size size{.width = 24, .height = 24};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Point first{.x = 4.25F, .y = 2};
    constexpr fungl::Point opposite{.x = 12.25F, .y = 10};
    fv::Path path;
    AddBox(path, first, opposite);
    const auto fill = fv::Fill::create(path, {.color = {.r = 1, .a = 0.5F}});
    ASSERT_TRUE(fill) << fill.error().message;
    fungl::RenderList list;
    const auto id = list.add(*fill);
    constexpr float spacing = 12;
    target->clear({.a = 1});
    const fungl::RenderScope smooth{*target, {.edges = fungl::EdgeMode::Smooth}};
    target->draw(list, {.edges = fungl::EdgeMode::Hard});
    target->draw(list, {.transform = {.ty = spacing}});
    auto copy = *fill;
    copy.color = {.g = 1, .a = fill->color.a};
    ASSERT_TRUE(list.update(id, copy));
    constexpr fungl::Transform2D reflect{.xx = -1, .tx = 20, .ty = spacing};
    ASSERT_TRUE(list.setTransform(id, reflect));
    target->draw(list);
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;

    EXPECT_NEAR(PixelAt(*image, 4, 5).r, 128, 1);
    EXPECT_EQ(PixelAt(*image, 12, 5).r, 0);
    EXPECT_NEAR(PixelAt(*image, 4, 17).r, 96, 2);
    const auto overlap = PixelAt(*image, 9, 17);
    EXPECT_NEAR(overlap.r, 64, 1);
    EXPECT_NEAR(overlap.g, 128, 1);
    EXPECT_NEAR(PixelAt(*image, 15, 17).g, 96, 2);
}

GPU_TEST(FillRendering, SwitchesBetweenDifferentPathsAndPreservesBothLobesOfASelfIntersection)
{
    constexpr fungl::Size size{.width = 60, .height = 20};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Point first{.x = 2, .y = 2};
    constexpr fungl::Point opposite{.x = 18, .y = 18};
    fv::Path path;
    path.moveTo(first).lineTo(opposite).lineTo({.x = first.x, .y = opposite.y}).lineTo({.x = opposite.x, .y = first.y});
    fv::Path box;
    AddBox(box, first, opposite);
    const auto bowTie = fv::Fill::create(path);
    const auto square = fv::Fill::create(box);
    ASSERT_TRUE(bowTie);
    ASSERT_TRUE(square);
    constexpr float step = 20;
    target->clear({.a = 0});
    const fungl::RenderScope smooth{*target, {.edges = fungl::EdgeMode::Smooth}};
    target->draw(*bowTie);
    target->draw(*square, {.transform = {.tx = step}});
    target->draw(*bowTie, {.transform = {.tx = 2 * step}});
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;

    for (const int offset : {0, 40})
    {
        EXPECT_EQ(PixelAt(*image, offset + 10, 4).a, 255);
        EXPECT_EQ(PixelAt(*image, offset + 10, 15).a, 255);
        EXPECT_EQ(PixelAt(*image, offset + 4, 10).a, 0);
        EXPECT_NEAR(PixelAt(*image, offset + 9, 9).a, 128, 1);
    }

    EXPECT_EQ(PixelAt(*image, 24, 10).a, 255);
}

GPU_TEST(FillRendering, ReplacesGrowingAndShrinkingPathsAroundAnUnchangedFill)
{
    // All rows keep their bounds. Only the number and position of contours change.
    constexpr std::string_view middle = "#.....#.....#";
    constexpr std::array<std::string_view, 6> patterns{"#...........#", "#.#.#.#.#.#.#", "#..#....#...#",
                                                       "#...#....#..#", "#.#..#..#.#.#", "#...#.......#"};
    constexpr fungl::Size size{.width = static_cast<int>(std::size(middle)), .height = 3};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    const auto fixed = FillRow(middle, 1);
    ASSERT_TRUE(fixed) << fixed.error().message;
    fungl::RenderList list;
    const auto top = list.add(*fixed);
    std::ignore = list.add(*fixed);
    const auto bottom = list.add(*fixed);

    for (auto&& [index, first, last] : std::views::zip(std::views::iota(0UZ), patterns, std::views::reverse(patterns)))
    {
        SCOPED_TRACE(index);
        const auto upper = FillRow(first, 0);
        const auto lower = FillRow(last, 2);
        ASSERT_TRUE(upper) << upper.error().message;
        ASSERT_TRUE(lower) << lower.error().message;
        ASSERT_TRUE(list.update(top, *upper));
        ASSERT_TRUE(list.update(bottom, *lower));
        target->clear();
        target->draw(list);
        const auto displayed = target->display();
        ASSERT_TRUE(displayed) << displayed.error().message;

        // Submit consecutive edits without a readback wait between them.
        if (index % 2 == 1)
        {
            const auto image = target->capture();
            ASSERT_TRUE(image) << image.error().message;
            CheckRow(*image, first, 0);
            CheckRow(*image, middle, 1);
            CheckRow(*image, last, 2);
        }
    }
}

GPU_TEST(FillRendering, ReusesAnEarlierGradientAfterSeveralLargeFills)
{
    // Two smaller gradients fit together in 64 KiB, three cross the boundary
    // and the large one exceeds it alone. Each stop occupies 32 bytes.
    constexpr auto small = 768UZ;
    constexpr auto large = 2304UZ;
    constexpr fungl::Point end{.x = 2};
    fv::Path box;
    AddBox(box, {}, {.x = end.x, .y = 1});
    const auto stripe = [&](std::size_t count, fungl::Color color) -> std::expected<fv::Fill, fungl::Error>
    {
        // A hard transition samples the first and last stops on adjacent pixels.
        constexpr fv::GradientStop white{.offset = 0.5F, .color = {.r = 1, .g = 1, .b = 1}};
        std::vector stops(count, white);
        stops.back().color = color;
        return fv::Fill::create(box, {.gradient = fv::Gradient::linear({}, end, stops)});
    };
    const auto red = stripe(small, {.r = 1});
    const auto green = stripe(small, {.g = 1});
    const auto blue = stripe(small, {.b = 1});
    const auto yellow = stripe(large, {.r = 1, .g = 1});
    const auto cyan = stripe(small, {.g = 1, .b = 1});
    ASSERT_TRUE(red && green && blue && yellow && cyan);
    const std::array stripes{*red, *green, *blue, *yellow, *cyan, *green};
    fungl::RenderList list;

    for (auto&& [column, fill] : std::views::zip(std::views::iota(0UZ), stripes))
    {
        ASSERT_TRUE(list.setTransform(list.add(fill), {.tx = end.x * static_cast<float>(column)}));
    }

    constexpr fungl::Size size{.width = 12, .height = 1};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    target->clear();
    target->draw(list);
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;
    CheckStripes(*image);
}

GPU_TEST(FillRendering, ReflectedHardEdgesKeepTheSameWidthAtPixelCenters)
{
    constexpr fungl::Size size{.width = 20, .height = 10};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Point first{.x = 4.5F, .y = 1};
    constexpr fungl::Point opposite{.x = 12.5F, .y = 9};
    fv::Path path;
    AddBox(path, first, opposite);
    const auto fill = fv::Fill::create(path, {.edges = fungl::EdgeMode::Hard});
    ASSERT_TRUE(fill);
    target->clear({.a = 0});
    target->draw(*fill, {.transform = {.xx = -1, .tx = static_cast<float>(size.width)}, .edges = fungl::EdgeMode::Smooth});
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;
    constexpr auto opaque = std::numeric_limits<std::uint8_t>::max();
    const auto covered =
        std::ranges::count_if(std::views::iota(0, size.width), [&](int x) { return PixelAt(*image, x, size.height / 2).a == opaque; });
    EXPECT_EQ(covered, 8);
}

GPU_TEST(FillRendering, PreservesAreaUnderRotationAndNonUniformScaling)
{
    constexpr fungl::Size size{.width = 48, .height = 48};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Point left{.x = -6};
    constexpr fungl::Point right{.x = 6};
    constexpr fungl::Point top{.y = -9};
    constexpr fungl::Point bottom{.y = 9};
    fv::Path lens;
    lens.moveTo(left).quadraticTo(top, right).quadraticTo(bottom, left);
    const auto fill = fv::Fill::create(lens);
    ASSERT_TRUE(fill);
    constexpr fungl::Point center{.x = 24.25F, .y = 23.75F};
    constexpr float angle = 37;
    constexpr float scaleX = 1.5F;
    constexpr float scaleY = 2;
    using Transform = fungl::Transform2D;
    const auto transform = Transform::translation(center) * Transform::rotation(angle) * Transform::scaling(scaleX, scaleY);
    target->clear({.a = 0});
    target->draw(*fill, {.transform = transform, .edges = fungl::EdgeMode::Smooth});
    const auto image = Capture(*target);
    ASSERT_TRUE(image) << image.error().message;

    // The lens consists of two parabolic segments. Its maximum height is
    // half the distance between the control points.
    constexpr double area = (right.x - left.x) * (bottom.y - top.y) / 3;
    constexpr double alpha = 255;
    constexpr double tolerance = 0.5;
    double covered{};

    for (const auto pixel : image->pixels())
    {
        covered += pixel.a / alpha;
    }

    EXPECT_NEAR(covered, area * scaleX * scaleY, tolerance);
}

GPU_TEST(FillRendering, TracksFilledQuadraticAndCubicEdgesUnderCameraZoom)
{
    constexpr fungl::Size size{.width = 224, .height = 192};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Point left{.x = -6, .y = -1.75F};
    constexpr fungl::Point control{.y = -6.25F};
    constexpr fungl::Point right{.x = 6, .y = left.y};
    constexpr fungl::Point start{.x = 6, .y = 4};
    constexpr fungl::Point first{.x = 2};
    constexpr fungl::Point second{.x = -2, .y = 8};
    constexpr fungl::Point end{.x = -6, .y = start.y};
    fv::Path path;
    path.moveTo(left).quadraticTo(control, right).lineTo(start).cubicTo(first, second, end).close();
    const auto fill = fv::Fill::create(path);
    ASSERT_TRUE(fill) << fill.error().message;
    fungl::scene::Scene scene;
    ASSERT_TRUE(scene.add(scene.root(), *fill));
    constexpr std::array zoomLevels{1, 4, 16};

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
        CheckColumns(*image, scale);
    }
}
