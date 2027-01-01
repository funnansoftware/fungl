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

GPU_TEST(TextScaleRendering, RetainedFlightNumberAndBearingMatchFreshPixelsThroughResizeAndDensityChanges)
{
    constexpr float points = 16;
    constexpr fungl::Size logical{.width = 120, .height = 16};
    constexpr std::array frames{
        std::tuple{fungl::Size{.width = 144, .height = 32}, 1.0F, "045"}, std::tuple{fungl::Size{.width = 200, .height = 50}, 1.25F, "045"},
        std::tuple{fungl::Size{.width = 270, .height = 72}, 1.5F, "128"}, std::tuple{fungl::Size{.width = 288, .height = 64}, 2.0F, "296"},
        std::tuple{fungl::Size{.width = 144, .height = 32}, 1.0F, "045"},
    };
    const auto font = fungl::Font::create(test::FontData(), points);
    ASSERT_TRUE(font) << font.error().message;
    fungl::Text label{*font};
    fungl::RenderList readout;
    const auto id = readout.add(label);

    for (const auto& [size, density, bearing] : frames)
    {
        SCOPED_TRACE(density);
        auto target = fungl::RenderTexture::create(size);
        ASSERT_TRUE(target) << target.error().message;
        label.text = std::format("BA704 {}\xC2\xB0", bearing);
        label.rasterScale = density;
        EXPECT_EQ(label.size(), logical);
        ASSERT_TRUE(readout.update(id, label));

        // Keep the readout four window units from the bottom right of each framebuffer.
        constexpr float inset = 4;
        const fungl::Point origin{.x = static_cast<float>(size.width) - ((logical.width + inset) * density),
                                  .y = static_cast<float>(size.height) - ((logical.height + inset) * density)};
        const auto placement = fungl::Transform2D::translation(origin) * fungl::Transform2D::scaling(density, density);
        ASSERT_TRUE(readout.setTransform(id, placement));
        const auto actual = Capture(*target, readout);
        ASSERT_TRUE(actual) << actual.error().message;
        ASSERT_EQ(actual->size(), size);

        const auto direct = fungl::Font::create(test::FontData(), points * density);
        ASSERT_TRUE(direct) << direct.error().message;
        fungl::Text reference{*direct};
        reference.text = label.text;
        reference.position = origin;
        const auto expected = Capture(*target, reference);
        ASSERT_TRUE(expected) << expected.error().message;
        ASSERT_EQ(expected->size(), size);

        // A degree mark has ink only in the upper half of the final cell.
        // A missing-glyph box would also light up the bottom half.
        constexpr float advance = 12;
        const auto left = static_cast<int>(origin.x + ((logical.width - advance) * density));
        const auto middle = static_cast<int>(origin.y + (points * density / 2));
        int degreeInk{};

        for (const auto& [i, a, b] : std::views::zip(std::views::iota(0UZ), actual->pixels(), expected->pixels()))
        {
            const auto x = static_cast<int>(i % static_cast<std::size_t>(size.width));
            const auto y = static_cast<int>(i / static_cast<std::size_t>(size.width));
            ASSERT_EQ(a, b) << x << ", " << y;

            if (x >= left && a.r != 0)
            {
                ASSERT_LT(y, middle);
                ++degreeInk;
            }
        }

        EXPECT_GT(degreeInk, 0);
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
