#include "Test.h"

#include "benchmark/aa/Quality.h"
#include "benchmark/aa/Renderer.h"
#include "support/Effect.h"

namespace
{
    constexpr fungl::Size Size{.width = 32, .height = 24};
    constexpr fungl::Color White{.r = 1, .g = 1, .b = 1};
    constexpr aa::Stroke Line{.start = {.x = 2, .y = 8}, .end = {.x = 30, .y = 8}, .width = 1, .color = White};
    constexpr aa::Stroke Ring{.start = {.x = 16, .y = 16}, .radius = 5, .width = 2, .color = White};

    auto ExpectHalfCoverage(const fungl::Image& image) -> void
    {
        // A one-pixel stroke centered on the boundary covers half of both rows.
        for (const int y : {7, 8})
        {
            const auto pixel = image.getPixel(12, y);
            ASSERT_TRUE(pixel);
            EXPECT_NEAR(pixel->r, 128, 1);
            EXPECT_EQ(pixel->a, 255);
        }
    }
}

UNIT_TEST(Antialiasing, ReferenceUsesPixelAreaAndFlatEnds)
{
    const auto image = aa::Reference(Size, std::array{Line, Ring});
    ASSERT_TRUE(image);
    ExpectHalfCoverage(*image);
    EXPECT_EQ(image->getPixel(1, 8).value(), fungl::Pixel{});
    EXPECT_EQ(image->getPixel(16, 16).value(), fungl::Pixel{});
    EXPECT_EQ(image->getPixel(20, 16)->r, 255);
}

UNIT_TEST(Antialiasing, MeasuresStrayPixelsAndMotionAndRejectsEmptyFrames)
{
    const auto reference = fungl::Image::create({.width = 2, .height = 1}, fungl::Pixel{});
    ASSERT_TRUE(reference);
    auto first = *reference;
    ASSERT_TRUE(first.setPixel(0, 0, {.r = 1}));
    auto stray = first;
    ASSERT_TRUE(stray.setPixel(1, 0, {.r = 3, .g = 3, .b = 3}));
    const auto result = aa::Compare(first, stray, first, first);
    ASSERT_TRUE(result);
    EXPECT_EQ(result->active, 1U);
    EXPECT_EQ(result->peak, 3);
    EXPECT_DOUBLE_EQ(result->mae, 3);
    EXPECT_DOUBLE_EQ(result->rms, 3);
    EXPECT_DOUBLE_EQ(result->motionRms, 3);
    EXPECT_FALSE(aa::Compare(first, *reference, first, first));
    const auto other = fungl::Image::create({.width = 1, .height = 1}, fungl::Pixel{.r = 3});
    ASSERT_TRUE(other);
    EXPECT_FALSE(aa::Compare(first, first, first, *other));
}

namespace
{
    auto CheckEdges(aa::Geometry geometry, aa::Sampling sampling) -> void
    {
        SCOPED_TRACE(static_cast<int>(geometry));
        constexpr std::array strokes{Line, Ring};
        auto renderer = aa::Renderer::create(Size, geometry, sampling);
        ASSERT_TRUE(renderer) << renderer.error().message;
        const auto image = renderer->capture(strokes);
        ASSERT_TRUE(image) << image.error().message;
        ExpectHalfCoverage(*image);
        EXPECT_EQ(image->getPixel(16, 16).value(), fungl::Pixel{});
        EXPECT_GT(image->getPixel(20, 16)->r, 200);
    }

    auto ExpectSampledEdges(const fungl::Texture& texture) -> void
    {
        auto destination = fungl::RenderTexture::create(Size);
        ASSERT_TRUE(destination);
        destination->draw(fungl::Sprite{.texture = texture});
        ASSERT_TRUE(destination->display());
        const auto image = destination->capture();
        ASSERT_TRUE(image);
        ExpectHalfCoverage(*image);
    }

    auto ExpectMotion(aa::Renderer& renderer, std::span<const aa::Stroke> first, std::span<const aa::Stroke> next) -> void
    {
        const auto reference = aa::Reference(Size, first);
        const auto moved = aa::Reference(Size, next);
        const auto actual = renderer.capture(first);
        const auto updated = renderer.capture(next);
        ASSERT_TRUE(reference && moved && actual && updated);
        const auto quality = aa::Compare(*reference, *actual, *moved, *updated);
        ASSERT_TRUE(quality) << quality.error().message;
        // Leave room for raster rounding and the 8x8 reference grid, while rejecting hard edges and stale frames.
        constexpr double tolerance = 12;
        EXPECT_LT(quality->rms, tolerance);
        EXPECT_LT(quality->motionRms, tolerance);
    }

    auto CheckMotion(aa::Geometry geometry) -> void
    {
        auto renderer = aa::Renderer::create(Size, geometry, aa::Sampling::Single);
        ASSERT_TRUE(renderer) << renderer.error().message;
        auto line = Line;
        constexpr float rise = 5;
        line.end.y -= rise;
        const std::array first{line, Ring};
        constexpr float quarter = 0.25F;
        line.start.y += quarter;
        line.end.y += quarter;
        auto ring = Ring;
        ring.start.x += quarter;
        const std::array next{line, ring};
        ExpectMotion(*renderer, first, next);
    }

    auto ExpectSingleSampleRejection(const fungl::ShaderBinding& binding) -> void
    {
        auto single = fungl::RenderTexture::create(Size);
        ASSERT_TRUE(single);
        single->draw(fungl::Rectangle{.size = Size, .color = White}, {.shader = binding});
        const auto result = single->display();
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, fungl::ErrorCode::IncompatibleShader);
    }

    class Multisampling : public testing::Test
    {
    protected:
        auto SetUp() -> void override
        {
            if (!target_ && target_.error().code == fungl::ErrorCode::MultisamplingUnsupported)
            {
                GTEST_SKIP() << target_.error().message;
            }

            ASSERT_TRUE(target_) << target_.error().message;
        }

        [[nodiscard]] auto target() -> fungl::RenderTexture&
        {
            return target_.value();
        }

    private:
        std::expected<fungl::RenderTexture, fungl::Error> target_ = fungl::RenderTexture::createMultisampled(Size);
    };
}

GPU_TEST(Antialiasing, ResolvesEdgesAndPreservesTheInteriorOfTheRing)
{
    CheckEdges(aa::Geometry::Analytic, aa::Sampling::Single);
    CheckEdges(aa::Geometry::Fringe, aa::Sampling::Single);
    CheckEdges(aa::Geometry::Plain, aa::Sampling::Supersampling);
    CheckEdges(aa::Geometry::Fine, aa::Sampling::Supersampling);
}

GPU_TEST(Antialiasing, TracksFractionalMotionOfARingAndDiagonalLine)
{
    CheckMotion(aa::Geometry::Analytic);
    CheckMotion(aa::Geometry::Fringe);
}

GPU_TEST(Antialiasing, SmoothLinesTrackTheAreaOfMovingSubpixelStrokes)
{
    auto renderer = aa::Renderer::create(Size, aa::Geometry::Plain, aa::Sampling::Smooth);
    ASSERT_TRUE(renderer) << renderer.error().message;
    constexpr aa::Stroke diagonal{.start = {.x = 3.5F, .y = 3}, .end = {.x = 28, .y = 21.25F}, .width = 0.75F, .color = White};
    constexpr std::array first{Line, diagonal};
    auto next = first;
    constexpr float step = 0.25F;
    next.front().start.y += step;
    next.back().end.x -= step;
    ExpectMotion(*renderer, first, next);
}

GPU_TEST_F(Multisampling, ResolvesAnalyticCoverageOnlyOnce)
{
    constexpr fungl::Line stroke{.start = {.x = 2, .y = 8.25F}, .end = {.x = 30, .y = 8.25F}, .edges = fungl::EdgeMode::Smooth};
    target().draw(stroke);
    ASSERT_TRUE(target().display());
    const auto image = target().capture();
    ASSERT_TRUE(image) << image.error().message;
    EXPECT_NEAR(image->getPixel(12, 7)->r, 64, 1);
    EXPECT_NEAR(image->getPixel(12, 8)->r, 191, 1);
}

GPU_TEST_F(Multisampling, ResolvesOnDisplayAndCanBeSampledAgain)
{
    target().draw(fungl::Line{.start = Line.start, .end = Line.end, .thickness = Line.width, .color = White});
    ASSERT_TRUE(target().waitIdle());
    const auto pending = target().capture();
    ASSERT_TRUE(pending);
    EXPECT_EQ(pending->getPixel(12, 8).value(), fungl::Pixel{});
    ASSERT_TRUE(target().display());
    ExpectSampledEdges(target().texture());
    target().clear(White);
    ASSERT_TRUE(target().display());
    const auto updated = target().capture();
    ASSERT_TRUE(updated);
    EXPECT_EQ(updated->getPixel(12, 8)->r, 255);
}

GPU_TEST_F(Multisampling, ShaderRequiresMatchingSampleCount)
{
    const auto effect = test::CreateEffect(target(), true);
    ASSERT_TRUE(effect) << effect.error().message;
    constexpr std::array tint{1.0F, 0.0F, 0.0F, 1.0F};
    const auto binding = effect->bind(std::as_bytes(std::span{tint}));
    ASSERT_TRUE(binding);
    const fungl::Rectangle rectangle{.size = Size, .color = White};
    target().draw(rectangle, {.shader = *binding});
    ASSERT_TRUE(target().display());
    const auto image = target().capture();
    ASSERT_TRUE(image);
    constexpr fungl::Pixel red{.r = 255};
    EXPECT_EQ(image->getPixel(0, 0).value(), red);
    ExpectSingleSampleRejection(*binding);
}
