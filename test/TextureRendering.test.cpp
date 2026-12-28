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
    // Widths that are not a multiple of the upload alignment leave padding in the texture.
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
    const auto texture = Solid(orange, {.filter = fungl::TextureFilter::Linear});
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
