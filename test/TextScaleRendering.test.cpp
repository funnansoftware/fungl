#include "Test.h"

import std;
import fungl;

#include "support/TestFont.h"

namespace
{
    constexpr float PointSize = 32;

    [[nodiscard]] auto Capture(fungl::RenderTexture& target, const auto& source, fungl::RenderState state = {})
        -> std::expected<fungl::Image, fungl::Error>
    {
        target.clear();
        target.draw(source, std::move(state));
        return target.display().and_then([&target] { return target.capture(); });
    }
}

GPU_TEST(TextScaleRendering, MatchesFreshFontPixelsAcrossDensityChangesAndBack)
{
    constexpr fungl::Size size{.width = 112, .height = 144};
    auto target = fungl::RenderTexture::create(size);
    const auto font = fungl::Font::create(test::FontData(), PointSize);
    ASSERT_TRUE(target && font);
    fungl::Text label{*font};
    label.text = "AV\nB!";
    label.position = {.x = 4, .y = 4};
    const auto logical = label.size();
    ASSERT_TRUE(logical) << logical.error().message;

    // Integral advances at every density isolate the diagonals of A and V
    // from any rounding of layout coordinates.
    for (const auto density : {1.25F, 1.5F, 2.0F, 1.0F})
    {
        SCOPED_TRACE(density);
        label.rasterScale = density;
        EXPECT_EQ(label.size(), *logical);
        const auto transform = fungl::Transform2D::scaling(density, density);
        const auto actual = Capture(*target, label, {.transform = transform});
        ASSERT_TRUE(actual) << actual.error().message;

        const auto direct = fungl::Font::create(test::FontData(), PointSize * density);
        ASSERT_TRUE(direct) << direct.error().message;
        fungl::Text reference{*direct};
        reference.text = label.text;
        reference.position = transform.apply(label.position);
        const auto expected = Capture(*target, reference);
        ASSERT_TRUE(expected) << expected.error().message;
        ASSERT_TRUE(std::ranges::any_of(expected->pixels(), [](fungl::Pixel pixel) { return pixel.r != 0; }));
        EXPECT_TRUE(std::ranges::equal(actual->pixels(), expected->pixels()));
    }
}

GPU_TEST(TextScaleRendering, MovesRetainedTextAcrossTheRadarRimAtDoubleScale)
{
    constexpr fungl::Size size{.width = 160, .height = 96};
    constexpr fungl::CircleMask mask{.center = {.x = 72, .y = 40}, .radius = 36};
    constexpr fungl::Viewport radar{.position = {.x = 8, .y = 8}, .size = {.width = 144, .height = 80}, .mask = mask};
    auto target = fungl::RenderTexture::create(size);
    const auto font = fungl::Font::create(test::FontData(), PointSize);
    const auto direct = fungl::Font::create(test::FontData(), PointSize * 2);
    ASSERT_TRUE(target && font && direct);
    fungl::Text label{*font};
    label.text = "AV";
    label.scale = 2;
    fungl::RenderList tracks;
    const auto id = tracks.add(label);
    label.rasterScale = 2;
    ASSERT_TRUE(tracks.update(id, label));
    fungl::Text reference{*direct};
    reference.text = label.text;

    for (const float x : {0.0F, 56.0F})
    {
        SCOPED_TRACE(x);
        const fungl::Point offset{.x = x, .y = 8};
        ASSERT_TRUE(tracks.setTransform(id, fungl::Transform2D::translation(offset)));
        const auto actual = Capture(*target, tracks, {.viewport = radar});
        ASSERT_TRUE(actual) << actual.error().message;
        reference.position = radar.position + offset;
        const auto full = Capture(*target, reference);
        ASSERT_TRUE(full) << full.error().message;
        const auto lit = [](fungl::Pixel pixel) { return pixel.r != 0; };
        const auto visible = std::ranges::count_if(actual->pixels(), lit);
        EXPECT_GT(visible, 0);
        EXPECT_LT(visible, std::ranges::count_if(full->pixels(), lit));

        for (const auto row : std::views::iota(0, size.height))
        {
            for (const auto column : std::views::iota(0, size.width))
            {
                const fungl::Point center{.x = static_cast<float>(column) + 0.5F, .y = static_cast<float>(row) + 0.5F};
                const bool inside = fungl::Distance(center, radar.position + mask.center) <= mask.radius;
                const auto pixel = full->getPixel(column, row);
                ASSERT_TRUE(pixel);
                ASSERT_EQ(actual->getPixel(column, row), inside ? *pixel : fungl::Pixel{}) << column << ", " << row;
            }
        }
    }
}
