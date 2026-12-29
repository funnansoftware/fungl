#include "Test.h"

import std;
import fungl;

namespace
{
    static_assert(std::copyable<fungl::Texture>);
    static_assert(!std::default_initializable<fungl::Texture>);

    class Texture : public ::testing::Test
    {
    protected:
        auto SetUp() -> void override
        {
            ASSERT_TRUE(image_) << image_.error().message;
        }

        [[nodiscard]] auto image() -> fungl::Image&
        {
            return *image_;
        }

    private:
        std::expected<fungl::Image, fungl::Error> image_{fungl::Image::create({.width = 65, .height = 2}, fungl::Pixel{.r = 255, .g = 128, .b = 0})};
    };
}

UNIT_TEST_F(Texture, RejectsMovedFromImagesBeforeInitializingVideo)
{
    const auto copy = std::move(image());
    EXPECT_EQ(copy.size().width, 65);
    const auto texture = fungl::Texture::create(image());
    ASSERT_FALSE(texture);
    EXPECT_EQ(texture.error().code, fungl::ErrorCode::InvalidImage);
}

#ifndef __EMSCRIPTEN__
GPU_TEST_F(Texture, RejectsOversizedTexturesAndAllowsAnotherUpload)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    const auto oversized = fungl::Image::create(fungl::Size{.width = 16385, .height = 1});
    ASSERT_TRUE(oversized) << oversized.error().message;
    const auto failed = fungl::Texture::create(*oversized);
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, fungl::ErrorCode::TextureCreationFailed);
    const auto valid = fungl::Texture::create(image());
    ASSERT_TRUE(valid) << valid.error().message;
}

GPU_TEST_F(Texture, SurvivesWindowReplacementAndRetainsItsUnpaddedSize)
{
    auto texture = fungl::Texture::create(image());
    ASSERT_TRUE(texture) << texture.error().message;
    EXPECT_EQ(texture->size(), (fungl::Size{.width = 65, .height = 2}));

    for (int i = 0; i < 2; ++i)
    {
        auto window = fungl::Window::create();
        ASSERT_TRUE(window) << window.error().message;
        window->draw(fungl::Sprite{.texture = *texture});
        const auto result = window->display();
        ASSERT_TRUE(result) << result.error().message;
        window->close();
    }
}

GPU_TEST_F(Texture, KeepsTheOptionsItWasCreatedWith)
{
    const auto plain = fungl::Texture::create(image());
    ASSERT_TRUE(plain) << plain.error().message;
    EXPECT_EQ(plain->options(), fungl::TextureOptions{});
    EXPECT_EQ(plain->options().filter, fungl::TextureFilter::Nearest);
    EXPECT_EQ(plain->options().wrap, fungl::TextureWrap::Clamp);

    constexpr fungl::TextureOptions options{.filter = fungl::TextureFilter::Linear};
    auto smooth = fungl::Texture::create(image(), options);
    ASSERT_TRUE(smooth) << smooth.error().message;
    const auto copy = *smooth;
    EXPECT_EQ(copy.options(), options);
    const auto moved = std::move(*smooth);
    EXPECT_EQ(moved.options(), options);
    EXPECT_EQ(smooth->options(), fungl::TextureOptions{});
}

GPU_TEST_F(Texture, RepeatingTexturesKeepTheirSizeAndOptionsAcrossUpdates)
{
    // Keep a clamped texture alive on the same device while creating each tile.
    const auto clamped = fungl::Texture::create(image());
    ASSERT_TRUE(clamped) << clamped.error().message;
    constexpr fungl::TextureOptions repeat{.wrap = fungl::TextureWrap::Repeat};
    constexpr std::array widths{1, 16, 32, 63, 64, 65, 128};

    for (const int width : widths)
    {
        SCOPED_TRACE(width);
        const auto tile = fungl::Image::create({.width = width, .height = 3});
        ASSERT_TRUE(tile) << tile.error().message;
        auto texture = fungl::Texture::create(*tile, repeat);
        ASSERT_TRUE(texture) << texture.error().message;
        const auto updated = texture->update(*tile);
        ASSERT_TRUE(updated) << updated.error().message;
        EXPECT_EQ(texture->size(), tile->size());
        EXPECT_EQ(texture->options(), repeat);
    }
}

GPU_TEST_F(Texture, RejectsUnknownFilterAndWrapValues)
{
    constexpr std::uint8_t unknown = 7;

    for (const auto options : {fungl::TextureOptions{.filter = std::bit_cast<fungl::TextureFilter>(unknown)},
                               fungl::TextureOptions{.wrap = std::bit_cast<fungl::TextureWrap>(unknown)}})
    {
        const auto rejected = fungl::Texture::create(image(), options);
        ASSERT_FALSE(rejected);
        EXPECT_EQ(rejected.error().code, fungl::ErrorCode::TextureCreationFailed);
    }
}

GPU_TEST_F(Texture, UpdatesOnlyFromAnImageOfTheSameSize)
{
    auto texture = fungl::Texture::create(image());
    ASSERT_TRUE(texture) << texture.error().message;

    for (int i = 0; i < 2; ++i)
    {
        const auto updated = texture->update(image());
        ASSERT_TRUE(updated) << updated.error().message;
    }

    const auto larger = fungl::Image::create({.width = 66, .height = 2});
    ASSERT_TRUE(larger) << larger.error().message;
    const auto mismatched = texture->update(*larger);
    ASSERT_FALSE(mismatched);
    EXPECT_EQ(mismatched.error().code, fungl::ErrorCode::InvalidImage);

    const auto taken = std::move(image());
    const auto empty = texture->update(image());
    ASSERT_FALSE(empty);
    EXPECT_EQ(empty.error().code, fungl::ErrorCode::InvalidImage);

    auto moved = std::move(*texture);
    const auto stale = texture->update(taken);
    ASSERT_FALSE(stale);
    EXPECT_EQ(stale.error().code, fungl::ErrorCode::InvalidOperation);
    const auto updated = moved.update(taken);
    ASSERT_TRUE(updated) << updated.error().message;
}

GPU_TEST_F(Texture, RejectsEmptyOrOutOfBoundsUpdateRegionsAndRecovers)
{
    auto texture = fungl::Texture::create(image());
    ASSERT_TRUE(texture) << texture.error().message;
    constexpr auto limit = std::numeric_limits<int>::max();
    constexpr auto minimum = std::numeric_limits<int>::min();
    constexpr std::array invalid{
        fungl::TextureRect{},
        fungl::TextureRect{.width = 0, .height = 1},
        fungl::TextureRect{.width = 1, .height = 0},
        fungl::TextureRect{.width = minimum, .height = 1},
        fungl::TextureRect{.width = 1, .height = -1},
        fungl::TextureRect{.x = -1, .width = 1, .height = 1},
        fungl::TextureRect{.y = minimum, .width = 1, .height = 1},
        fungl::TextureRect{.x = 64, .width = 2, .height = 1},
        fungl::TextureRect{.y = 1, .width = 1, .height = 2},
        fungl::TextureRect{.x = limit, .width = 1, .height = 1},
        fungl::TextureRect{.y = 1, .width = 1, .height = limit},
    };

    for (const auto region : invalid)
    {
        const auto result = texture->update(image(), region);
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, fungl::ErrorCode::InvalidImage);
    }

    constexpr fungl::TextureRect corner{.x = 64, .y = 1, .width = 1, .height = 1};
    const auto updated = texture->update(image(), corner);
    EXPECT_TRUE(updated) << updated.error().message;
}

GPU_TEST_F(Texture, RegionUpdatesRequireAMatchingImageAndLiveTexture)
{
    auto texture = fungl::Texture::create(image());
    ASSERT_TRUE(texture) << texture.error().message;
    constexpr fungl::TextureRect pixel{.width = 1, .height = 1};
    const auto smaller = fungl::Image::create({.width = 1, .height = 1});
    ASSERT_TRUE(smaller) << smaller.error().message;
    const auto mismatched = texture->update(*smaller, pixel);
    ASSERT_FALSE(mismatched);
    EXPECT_EQ(mismatched.error().code, fungl::ErrorCode::InvalidImage);

    const auto taken = std::move(image());
    const auto empty = texture->update(image(), pixel);
    ASSERT_FALSE(empty);
    EXPECT_EQ(empty.error().code, fungl::ErrorCode::InvalidImage);
    auto moved = std::move(*texture);
    const auto stale = texture->update(taken, pixel);
    ASSERT_FALSE(stale);
    EXPECT_EQ(stale.error().code, fungl::ErrorCode::InvalidOperation);
    EXPECT_TRUE(moved.update(taken, pixel));
}
#endif
