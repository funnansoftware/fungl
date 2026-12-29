#include "Test.h"

import std;
import fungl;

#include "support/WindowTestAccess.h"

namespace
{
    constexpr fungl::Pixel Red{.r = 255};
    constexpr fungl::Pixel Green{.g = 255};
    constexpr fungl::Pixel Blue{.b = 255};
    constexpr fungl::Pixel Black{};
    constexpr fungl::Pixel White{.r = 255, .g = 255, .b = 255};
    constexpr fungl::Color ClearColor{.b = 1};
    // Exercise a row narrower than the transfer alignment.
    constexpr fungl::Size SolidSize{.width = 5, .height = 3};
    // Allow for rounding differences between GPU drivers.
    constexpr int Tolerance = 3;

    [[nodiscard]] auto Solid(fungl::Pixel color, fungl::TextureOptions options = {}) -> std::expected<fungl::Texture, fungl::Error>
    {
        return fungl::Image::create(SolidSize, color)
            .and_then([options](const fungl::Image& image) { return fungl::Texture::create(image, options); });
    }

    [[nodiscard]] auto BlackAndWhite(fungl::TextureFilter filter) -> std::expected<fungl::Texture, fungl::Error>
    {
        constexpr std::array pixels{Black, White};
        return fungl::Image::create({.width = 2, .height = 1}, pixels)
            .and_then([filter](const fungl::Image& image) { return fungl::Texture::create(image, {.filter = filter}); });
    }

    // Present the recorded frame and read it back.
    [[nodiscard]] auto Present(fungl::Window& window) -> std::expected<fungl::Image, fungl::Error>
    {
        return window.display().and_then([&window] { return test::CaptureFrame(window); });
    }

    auto ExpectPixel(const fungl::Image& image, int x, int y, fungl::Pixel expected) -> void
    {
        SCOPED_TRACE(std::format("pixel ({}, {})", x, y));
        const auto actual = image.getPixel(x, y);
        ASSERT_TRUE(actual) << actual.error().message;
        EXPECT_NEAR(actual->r, expected.r, Tolerance);
        EXPECT_NEAR(actual->g, expected.g, Tolerance);
        EXPECT_NEAR(actual->b, expected.b, Tolerance);
        EXPECT_NEAR(actual->a, expected.a, Tolerance);
    }

    // Keep the frame for inspection when an assertion about it has failed.
    auto SaveOnFailure(const fungl::Image& image, std::string_view name) -> void
    {
        if (::testing::Test::HasFailure())
        {
            const std::filesystem::path file{std::format("texture-{}.png", name)};
            const auto saved = image.savePng(file);
            EXPECT_TRUE(saved) << saved.error().message;
        }
    }

    // Two 40 by 24 sprites with their centers at these positions.
    constexpr fungl::Point LeftSprite{.x = 8, .y = 8};
    constexpr fungl::Point RightSprite{.x = 64, .y = 8};
    constexpr fungl::Size SpriteSize{.width = 40, .height = 24};
    constexpr int LeftX = 28;
    constexpr int RightX = 84;
    constexpr int SpriteY = 20;

    // A black and white pair magnified 32 times. The texel centers are at 16 and 48.
    constexpr fungl::Size RampSize{.width = 64, .height = 16};
    constexpr int RampY = 8;
    constexpr int BeforeStep = 31;
    constexpr int AfterStep = 32;

    auto ExpectRamp(const fungl::Image& image) -> void
    {
        constexpr int low = 64;
        constexpr int high = 192;
        const auto before = image.getPixel(BeforeStep, RampY);
        const auto after = image.getPixel(AfterStep, RampY);
        ASSERT_TRUE(before && after);
        EXPECT_GT(before->r, low);
        EXPECT_LT(after->r, high);
        EXPECT_LT(before->r, after->r);
        ExpectPixel(image, 0, RampY, Black);
        ExpectPixel(image, RampSize.width - 1, RampY, White);
    }

    auto ExpectStep(const fungl::Image& image) -> void
    {
        ExpectPixel(image, BeforeStep, RampY, Black);
        ExpectPixel(image, AfterStep, RampY, White);
    }

    // The source image and the 65-texel patch have different row pitches.
    constexpr fungl::Size Canvas{.width = 193, .height = test::CaptureSize.height / 2};
    constexpr fungl::TextureRect Patch{.x = 63, .y = 24, .width = 65, .height = 3};
    constexpr fungl::TextureRect Corner{.x = Canvas.width - 1, .y = Canvas.height - 1, .width = 1, .height = 1};

    auto ExpectPatches(const fungl::Image& frame, int top) -> void
    {
        constexpr int left = Patch.x;
        constexpr int right = left + Patch.width - 1;
        const int first = top + Patch.y;
        const int last = first + Patch.height - 1;
        ExpectPixel(frame, left, first, White);
        ExpectPixel(frame, right, first, Green);
        ExpectPixel(frame, left, first + 1, Green);
        ExpectPixel(frame, right, first + 1, Black);
        ExpectPixel(frame, left, last, Green);
        ExpectPixel(frame, right, last, Green);

        ExpectPixel(frame, left - 1, first, Red);
        ExpectPixel(frame, right + 1, last, Red);
        ExpectPixel(frame, left, first - 1, Red);
        ExpectPixel(frame, right, last + 1, Red);
        ExpectPixel(frame, Corner.x - 1, top + Corner.y, Red);
        ExpectPixel(frame, Corner.x, top + Corner.y, White);
        ExpectPixel(frame, 0, top, Blue);
        ExpectPixel(frame, 1, top, Red);
    }
}

GPU_TEST(TextureRendering, UpdateChangesImmediateAndRetainedSprites)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    auto texture = Solid(Red);
    ASSERT_TRUE(texture) << texture.error().message;
    auto copy = *texture;
    const fungl::Sprite immediate{.texture = copy, .position = LeftSprite, .size = SpriteSize};
    fungl::RenderList list;
    std::ignore = list.add(fungl::Sprite{.texture = *texture, .position = RightSprite, .size = SpriteSize});

    const auto frame = [&]
    {
        window->clear(ClearColor);
        window->draw(immediate);
        window->draw(list);
        return Present(*window);
    };

    const auto before = frame();
    ASSERT_TRUE(before) << before.error().message;
    ExpectPixel(*before, LeftX, SpriteY, Red);
    ExpectPixel(*before, RightX, SpriteY, Red);
    ExpectPixel(*before, 0, 0, Blue);
    SaveOnFailure(*before, "update-before");

    // Update twice so that the second one reuses the staging buffer.
    for (const auto color : {White, Green})
    {
        const auto image = fungl::Image::create(SolidSize, color);
        ASSERT_TRUE(image) << image.error().message;
        const auto updated = texture->update(*image);
        ASSERT_TRUE(updated) << updated.error().message;
        const auto after = frame();
        ASSERT_TRUE(after) << after.error().message;
        ExpectPixel(*after, LeftX, SpriteY, color);
        ExpectPixel(*after, RightX, SpriteY, color);
        ExpectPixel(*after, 0, 0, Blue);
        SaveOnFailure(*after, "update-after");
    }
}

GPU_TEST(TextureRendering, UpdateShowsInFramesRecordedEarlier)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    auto texture = Solid(Red);
    ASSERT_TRUE(texture) << texture.error().message;
    const auto green = fungl::Image::create(SolidSize, Green);
    const auto white = fungl::Image::create(SolidSize, White);
    ASSERT_TRUE(green && white);

    window->clear(ClearColor);
    window->draw(fungl::Sprite{.texture = *texture, .position = LeftSprite, .size = SpriteSize});
    ASSERT_TRUE(texture->update(*green));
    const auto presented = Present(*window);
    ASSERT_TRUE(presented) << presented.error().message;
    ExpectPixel(*presented, LeftX, SpriteY, Green);
    SaveOnFailure(*presented, "recorded-before");

    // Redraw the displayed frame, as a live resize does.
    ASSERT_TRUE(texture->update(*white));
    const auto replayed = test::CaptureFrame(*window);
    ASSERT_TRUE(replayed) << replayed.error().message;
    ExpectPixel(*replayed, LeftX, SpriteY, White);
    SaveOnFailure(*replayed, "replayed");
}

GPU_TEST(TextureRendering, PartialUpdatesPreserveSurroundingPixelsAcrossSharedSprites)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    auto image = fungl::Image::create(Canvas, Red);
    ASSERT_TRUE(image) << image.error().message;
    auto texture = fungl::Texture::create(*image);
    ASSERT_TRUE(texture) << texture.error().message;
    auto copy = *texture;
    fungl::RenderList list;
    std::ignore = list.add(fungl::Sprite{.texture = *texture, .position = {.y = static_cast<float>(Canvas.height)}});
    window->clear(ClearColor);
    window->draw(fungl::Sprite{.texture = copy});
    window->draw(list);

    // Grow the transfer buffer from a single pixel to the larger patch below.
    image->pixels().front() = Blue;
    ASSERT_TRUE(copy.update(*image, {.width = 1, .height = 1}));

    // Every pixel outside the patch differs from the texture. Mark two rows to expose stride and offset errors.
    std::ranges::fill(image->pixels(), Green);
    ASSERT_TRUE(image->setPixel(Patch.x, Patch.y, White));
    ASSERT_TRUE(image->setPixel(Patch.x + Patch.width - 1, Patch.y + 1, Black));
    ASSERT_TRUE(texture->update(*image, Patch));

    // Reuse the staging buffer before presenting. The second upload must preserve the first.
    std::ranges::fill(image->pixels(), White);
    ASSERT_TRUE(copy.update(*image, Corner));

    // Reject the whole edit, including the valid pixel immediately left of the corner.
    constexpr fungl::TextureRect overrun{.x = Corner.x - 1, .y = Corner.y, .width = 3, .height = 1};
    const auto rejected = copy.update(*image, overrun);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, fungl::ErrorCode::InvalidImage);

    const auto frame = Present(*window);
    ASSERT_TRUE(frame) << frame.error().message;
    ExpectPatches(*frame, 0);
    ExpectPatches(*frame, Canvas.height);
    SaveOnFailure(*frame, "partial");
}

GPU_TEST(TextureRendering, LinearFilteringInterpolatesWhereNearestSteps)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    const auto nearest = BlackAndWhite(fungl::TextureFilter::Nearest);
    const auto linear = BlackAndWhite(fungl::TextureFilter::Linear);
    ASSERT_TRUE(nearest && linear);

    window->clear(ClearColor);
    window->draw(fungl::Sprite{.texture = *nearest, .size = RampSize});
    const auto stepped = Present(*window);
    ASSERT_TRUE(stepped) << stepped.error().message;
    ExpectStep(*stepped);
    SaveOnFailure(*stepped, "nearest");

    window->clear(ClearColor);
    window->draw(fungl::Sprite{.texture = *linear, .size = RampSize});
    const auto ramp = Present(*window);
    ASSERT_TRUE(ramp) << ramp.error().message;
    ExpectRamp(*ramp);
    SaveOnFailure(*ramp, "linear");
}

GPU_TEST(TextureRendering, LinearFilteringKeepsTheRightEdgeOpaque)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    constexpr fungl::Pixel orange{.r = 200, .g = 100, .b = 50};
    auto texture = Solid(orange, {.filter = fungl::TextureFilter::Linear});
    ASSERT_TRUE(texture) << texture.error().message;
    constexpr int scale = 16;
    constexpr fungl::Size size{.width = SolidSize.width * scale, .height = SolidSize.height * scale};

    window->clear(ClearColor);
    window->draw(fungl::Sprite{.texture = *texture, .size = size});
    const auto frame = Present(*window);
    ASSERT_TRUE(frame) << frame.error().message;

    // Only the last half texel samples beyond the image.
    for (const int x : std::views::iota(size.width - (scale / 2), size.width))
    {
        ExpectPixel(*frame, x, size.height / 2, orange);
    }

    ExpectPixel(*frame, size.width, size.height / 2, Blue);
    SaveOnFailure(*frame, "edge");

    // The padding beyond the last column must follow its new color on the next redraw.
    constexpr fungl::TextureRect column{.x = SolidSize.width - 1, .width = 1, .height = SolidSize.height};
    const auto image = fungl::Image::create(SolidSize, Green);
    ASSERT_TRUE(image) << image.error().message;
    ASSERT_TRUE(texture->update(*image, column));
    const auto updated = test::CaptureFrame(*window);
    ASSERT_TRUE(updated) << updated.error().message;
    ExpectPixel(*updated, 0, size.height / 2, orange);
    ExpectPixel(*updated, size.width - 1, size.height / 2, Green);
    SaveOnFailure(*updated, "partial-edge");
}

GPU_TEST(TextureRendering, RepeatTilesTheSourceInBothDirections)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    constexpr fungl::Size tile{.width = 64, .height = 2};
    constexpr int half = tile.width / 2;
    auto image = fungl::Image::create(tile);
    ASSERT_TRUE(image) << image.error().message;

    // Red then green in the first row, and the reverse in the second.
    for (const int y : std::views::iota(0, tile.height))
    {
        for (const int x : std::views::iota(0, tile.width))
        {
            ASSERT_TRUE(image->setPixel(x, y, (x < half) == (y == 0) ? Red : Green));
        }
    }

    const auto texture = fungl::Texture::create(*image, {.wrap = fungl::TextureWrap::Repeat});
    ASSERT_TRUE(texture) << texture.error().message;
    constexpr int offset = -48;
    constexpr int rowHeight = 16;
    constexpr fungl::Size destination{.width = 256, .height = 4 * rowHeight};

    window->clear(ClearColor);
    window->draw(fungl::Sprite{
        .texture = *texture, .size = destination, .source = {.x = offset, .y = -tile.height, .width = destination.width, .height = 2 * tile.height}});
    const auto frame = Present(*window);
    ASSERT_TRUE(frame) << frame.error().message;

    for (const int row : std::views::iota(0, 4))
    {
        for (const int x : {8, 24, 56, 88, 120, 200, 248})
        {
            const int texel = (((x + offset) % tile.width) + tile.width) % tile.width;
            ExpectPixel(*frame, x, (row * rowHeight) + (rowHeight / 2), (texel < half) == (row % 2 == 0) ? Red : Green);
        }
    }

    SaveOnFailure(*frame, "repeat");
}

GPU_TEST(TextureRendering, RepeatFiltersAcrossBothSeamsAfterARightEdgeUpdate)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    constexpr std::array tiles{fungl::Size{.width = 16, .height = 16}, fungl::Size{.width = 32, .height = 32}, fungl::Size{.width = 65, .height = 3}};

    for (const auto tile : tiles)
    {
        SCOPED_TRACE(tile.width);
        auto image = fungl::Image::create(tile, Red);
        ASSERT_TRUE(image) << image.error().message;
        auto nearest = fungl::Texture::create(*image, {.wrap = fungl::TextureWrap::Repeat});
        auto linear = fungl::Texture::create(*image, {.filter = fungl::TextureFilter::Linear, .wrap = fungl::TextureWrap::Repeat});
        ASSERT_TRUE(nearest) << nearest.error().message;
        ASSERT_TRUE(linear) << linear.error().message;

        // The left column must stay red even though the source image has changed everywhere.
        std::ranges::fill(image->pixels(), Green);
        image->pixels().back() = White;
        const fungl::TextureRect edge{.x = tile.width - 1, .width = 1, .height = tile.height};
        ASSERT_TRUE(nearest->update(*image, edge));
        ASSERT_TRUE(linear->update(*image, edge));

        // Include one extra texel on each side. Start on the last row, then wrap to the first.
        const fungl::TextureRect source{.x = -1, .y = -1, .width = tile.width + 2, .height = tile.height};
        const fungl::Size size{.width = 2 * source.width, .height = source.height};
        const fungl::Point below{.y = static_cast<float>(size.height)};
        window->clear(ClearColor);
        window->draw(fungl::Sprite{.texture = *nearest, .size = size, .source = source});
        window->draw(fungl::Sprite{.texture = *linear, .position = below, .size = size, .source = source});
        const auto frame = Present(*window);
        ASSERT_TRUE(frame) << frame.error().message;

        // At double width the samples straddle each boundary by a quarter texel.
        constexpr std::uint8_t full = 255;
        constexpr std::uint8_t low = 64;
        constexpr std::uint8_t high = full - low;

        for (const int seam : {2, size.width - 2})
        {
            ExpectPixel(*frame, seam - 1, 0, White);
            ExpectPixel(*frame, seam, 0, Red);
            ExpectPixel(*frame, seam - 1, 1, Green);
            ExpectPixel(*frame, seam, 1, Red);
            ExpectPixel(*frame, seam - 1, size.height, {.r = full, .g = high, .b = high});
            ExpectPixel(*frame, seam, size.height, {.r = full, .g = low, .b = low});
            ExpectPixel(*frame, seam - 1, size.height + 1, {.r = low, .g = high});
            ExpectPixel(*frame, seam, size.height + 1, {.r = high, .g = low});
        }

        SaveOnFailure(*frame, std::format("repeat-edge-{}", tile.width));
    }
}

GPU_TEST(TextureRendering, ARetainedEntryUsesItsNewTexturesFilter)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    const auto nearest = BlackAndWhite(fungl::TextureFilter::Nearest);
    const auto linear = BlackAndWhite(fungl::TextureFilter::Linear);
    ASSERT_TRUE(nearest && linear);
    fungl::RenderList list;
    const auto id = list.add(fungl::Sprite{.texture = *nearest, .size = RampSize});

    window->clear(ClearColor);
    window->draw(list);
    const auto before = Present(*window);
    ASSERT_TRUE(before) << before.error().message;
    ExpectStep(*before);
    SaveOnFailure(*before, "retained-nearest");

    ASSERT_TRUE(list.update(id, fungl::Sprite{.texture = *linear, .size = RampSize}));
    window->clear(ClearColor);
    window->draw(list);
    const auto after = Present(*window);
    ASSERT_TRUE(after) << after.error().message;
    ExpectRamp(*after);
    SaveOnFailure(*after, "retained-linear");
}
