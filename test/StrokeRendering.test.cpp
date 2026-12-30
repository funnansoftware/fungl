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
