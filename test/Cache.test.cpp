#include "Test.h"

import std;
import fungl;
import fungl.assets;

#include "support/TestFont.h"

namespace
{
    static_assert(!std::is_copy_constructible_v<fungl::assets::Cache>);
    static_assert(!std::is_copy_assignable_v<fungl::assets::Cache>);

    constexpr fungl::Size Texel{.width = 1, .height = 1};
    constexpr fungl::Pixel Red{.r = 255};
    constexpr fungl::Pixel Blue{.b = 255};
    constexpr float Small = 16;
    constexpr float Large = 32;

    class Cache : public testing::Test
    {
    protected:
        auto SetUp() -> void override
        {
            const auto directory = std::filesystem::temp_directory_path() / ("fungl-cache-" + std::to_string(std::random_device{}()));
            ASSERT_TRUE(std::filesystem::create_directory(directory));
            path_ = directory / u8"F\u00FCngl.bin";
        }

        auto TearDown() -> void override
        {
            if (!std::empty(path_))
            {
                std::error_code error;
                std::ignore = std::filesystem::remove(path_, error);
                EXPECT_FALSE(error) << error.message();
                EXPECT_TRUE(std::filesystem::remove(path_.parent_path()));
            }
        }

        auto writeImage(fungl::Pixel color) const -> void
        {
            const auto image = fungl::Image::create(Texel, color);
            ASSERT_TRUE(image) << image.error().message;
            const auto saved = image->savePng(path_);
            ASSERT_TRUE(saved) << saved.error().message;
        }

        auto writeFont() const -> void
        {
            std::ofstream file{path_, std::ios::binary};

            for (const auto byte : test::FontData())
            {
                file.put(std::to_integer<char>(byte));
            }

            file.close();
            ASSERT_TRUE(file);
        }

        [[nodiscard]] auto path() const -> const std::filesystem::path&
        {
            return path_;
        }

    private:
        std::filesystem::path path_;
    };
}

UNIT_TEST_F(Cache, PublishesOnlySuccessfulImageReloads)
{
    fungl::assets::Cache cache;
    EXPECT_FALSE(cache.image(path()));
    ASSERT_NO_FATAL_FAILURE(writeImage(Red));
    const auto original = cache.image(path());
    ASSERT_TRUE(original) << original.error().message;

    ASSERT_NO_FATAL_FAILURE(writeImage(Blue));
    EXPECT_EQ(cache.image(path()), *original);
    const auto updated = cache.reloadImage(path());
    ASSERT_TRUE(updated) << updated.error().message;
    EXPECT_NE(*updated, *original);
    EXPECT_EQ((*original)->getPixel(0, 0), Red);
    EXPECT_EQ((*updated)->getPixel(0, 0), Blue);

    ASSERT_NO_FATAL_FAILURE(writeFont());
    const auto failed = cache.reloadImage(path());
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, fungl::ErrorCode::ImageLoadFailed);
    EXPECT_EQ(cache.image(path()), *updated);
}

UNIT_TEST_F(Cache, MovesOwnedImagesAndInvalidatesOnlyTheExactPath)
{
    ASSERT_NO_FATAL_FAILURE(writeImage(Red));
    fungl::assets::Cache original;
    std::weak_ptr<const fungl::Image> cached;

    {
        const auto image = original.image(path());
        ASSERT_TRUE(image) << image.error().message;
        cached = *image;
    }

    auto moved = std::move(original);
    fungl::assets::Cache cache;
    cache = std::move(moved);
    ASSERT_FALSE(cached.expired());
    const auto alias = path().parent_path() / "." / path().filename();
    ASSERT_NO_FATAL_FAILURE(writeImage(Blue));
    const auto other = cache.image(alias);
    ASSERT_TRUE(other) << other.error().message;
    EXPECT_EQ((*other)->getPixel(0, 0), Blue);
    EXPECT_EQ(cache.image(path()), cached.lock());

    cache.invalidate(path());
    EXPECT_TRUE(cached.expired());
    ASSERT_TRUE(std::filesystem::remove(path()));
    EXPECT_FALSE(cache.image(path()));
    EXPECT_EQ(cache.image(alias), *other);
    cache.clear();
    EXPECT_FALSE(cache.image(alias));
    EXPECT_EQ((*other)->getPixel(0, 0), Blue);
}

UNIT_TEST_F(Cache, ReloadsOneFontSizeAndInvalidatesAllSizesAtThePath)
{
    ASSERT_NO_FATAL_FAILURE(writeFont());
    std::shared_ptr<const fungl::Font> original;

    {
        fungl::assets::Cache cache;
        const auto small = cache.font(path(), Small);
        const auto large = cache.font(path(), Large);
        ASSERT_TRUE(small) << small.error().message;
        ASSERT_TRUE(large) << large.error().message;
        EXPECT_NE(*small, *large);
        original = *small;
        const auto updated = cache.reloadFont(path(), Small);
        ASSERT_TRUE(updated) << updated.error().message;
        EXPECT_NE(*updated, original);

        ASSERT_NO_FATAL_FAILURE(writeImage(Red));
        const auto failed = cache.reloadFont(path(), Small);
        ASSERT_FALSE(failed);
        EXPECT_EQ(failed.error().code, fungl::ErrorCode::FontLoadFailed);
        EXPECT_EQ(cache.font(path(), Small), *updated);
        EXPECT_EQ(cache.font(path(), Large), *large);
        ASSERT_TRUE(cache.image(path()));
        cache.invalidate(path());
        EXPECT_FALSE(cache.font(path(), Small));
        EXPECT_FALSE(cache.font(path(), Large));
        ASSERT_TRUE(std::filesystem::remove(path()));
        EXPECT_FALSE(cache.image(path()));
    }

    // Rasterize for the first time after the backing file and cache are gone.
    const auto label = fungl::Text::create(*original, "fungl");
    ASSERT_TRUE(label) << label.error().message;
    const auto size = label->size();
    ASSERT_TRUE(size) << size.error().message;
    EXPECT_GT(size->width, 0);
}

UNIT_TEST_F(Cache, RejectsInvalidFontSizesBeforeLookingUpACachedFace)
{
    ASSERT_NO_FATAL_FAILURE(writeFont());
    fungl::assets::Cache cache;
    const auto valid = cache.font(path(), Small);
    ASSERT_TRUE(valid) << valid.error().message;

    for (const auto size : {0.0F, -1.0F, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
    {
        const auto invalid = cache.font(path(), size);
        ASSERT_FALSE(invalid);
        EXPECT_EQ(invalid.error().code, fungl::ErrorCode::FontLoadFailed);
        EXPECT_FALSE(cache.reloadFont(path(), size));
        EXPECT_EQ(cache.font(path(), Small), *valid);
    }
}

UNIT_TEST_F(Cache, RejectsInvalidPathsAndRequiresARegularFontFile)
{
    ASSERT_NO_FATAL_FAILURE(writeFont());
    auto truncated = path();
    truncated += std::filesystem::path::value_type{};
    truncated += "extra";
    fungl::assets::Cache cache;
    const auto image = fungl::Image::create(Texel, Red);
    ASSERT_TRUE(image);
    const auto directory = cache.font(path().parent_path(), Small);
    ASSERT_FALSE(directory);
    EXPECT_EQ(directory.error().code, fungl::ErrorCode::FontLoadFailed);

    for (const auto& invalid : {std::filesystem::path{}, truncated})
    {
        const auto font = cache.font(invalid, Small);
        ASSERT_FALSE(font);
        EXPECT_EQ(font.error().code, fungl::ErrorCode::FontLoadFailed);
        const auto texture = cache.replaceTexture(invalid, *image);
        ASSERT_FALSE(texture);
        EXPECT_EQ(texture.error().code, fungl::ErrorCode::ImageLoadFailed);
    }
}

#ifndef __EMSCRIPTEN__
namespace
{
    constexpr fungl::Pixel Green{.g = 255};
    constexpr fungl::TextureOptions Linear{.filter = fungl::TextureFilter::Linear};
    constexpr fungl::TextureOptions Repeat{.wrap = fungl::TextureWrap::Repeat};

    auto ExpectTexel(const fungl::Texture& texture, fungl::Pixel pixel) -> void
    {
        auto target = fungl::RenderTexture::create(Texel);
        ASSERT_TRUE(target) << target.error().message;
        target->draw(fungl::Sprite{.texture = texture});
        const auto displayed = target->display();
        ASSERT_TRUE(displayed) << displayed.error().message;
        const auto frame = target->capture();
        ASSERT_TRUE(frame) << frame.error().message;
        ASSERT_EQ(frame->size(), Texel);
        EXPECT_EQ(frame->getPixel(0, 0), pixel);
    }
}

GPU_TEST_F(Cache, SharesDecodedPixelsButKeysTexturesByFilterAndWrap)
{
    ASSERT_NO_FATAL_FAILURE(writeImage(Red));
    fungl::assets::Cache cache;
    const auto plain = cache.texture(path());
    ASSERT_TRUE(plain) << plain.error().message;
    ASSERT_TRUE(std::filesystem::remove(path()));

    // Even a new sampler combination must work without another file read.
    const auto original = cache.image(path());
    ASSERT_TRUE(original);
    constexpr fungl::TextureOptions both{.filter = fungl::TextureFilter::Linear, .wrap = fungl::TextureWrap::Repeat};

    for (const auto options : {fungl::TextureOptions{}, Linear, Repeat, both})
    {
        const auto variant = cache.texture(path(), options);
        ASSERT_TRUE(variant) << variant.error().message;
        EXPECT_EQ((*variant)->options(), options);
        EXPECT_EQ(cache.texture(path(), options), *variant);
        EXPECT_EQ(cache.image(path()), *original);
        EXPECT_EQ(*variant == *plain, options == fungl::TextureOptions{});
    }

    cache.invalidate(path());
    EXPECT_FALSE(cache.texture(path()));
    EXPECT_FALSE(cache.texture(path(), both));
    ExpectTexel(**plain, Red);
}

GPU_TEST_F(Cache, FailedReloadsPreserveTheImageAndEveryTextureUntilRetry)
{
    ASSERT_NO_FATAL_FAILURE(writeImage(Red));
    fungl::assets::Cache cache;
    const auto image = cache.image(path());
    const auto plain = cache.texture(path());
    const auto tile = cache.texture(path(), Repeat);
    ASSERT_TRUE(image && plain && tile);
    const auto unchanged = [&]
    {
        EXPECT_EQ(cache.image(path()), *image);
        EXPECT_EQ(cache.texture(path()), *plain);
        EXPECT_EQ(cache.texture(path(), Repeat), *tile);
    };

    ASSERT_TRUE(std::filesystem::remove(path()));
    EXPECT_FALSE(cache.reloadTexture(path()));
    unchanged();
    std::ofstream corrupt{path(), std::ios::binary};
    corrupt << "invalid PNG";
    corrupt.close();
    ASSERT_TRUE(corrupt);
    EXPECT_FALSE(cache.reloadTexture(path()));
    unchanged();

    // A valid PNG can decode successfully and still exceed the GPU dimension limit.
    const auto wide = fungl::Image::create({.width = 16385, .height = 1}, Blue);
    ASSERT_TRUE(wide && wide->savePng(path()));
    const auto rejected = cache.reloadTexture(path(), Repeat);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, fungl::ErrorCode::TextureCreationFailed);
    unchanged();

    ASSERT_NO_FATAL_FAILURE(writeImage(Green));
    const auto retry = cache.reloadTexture(path(), Repeat);
    ASSERT_TRUE(retry) << retry.error().message;
    EXPECT_EQ((*retry)->options(), Repeat);
    EXPECT_EQ(cache.texture(path(), Repeat), *retry);
    const auto refreshed = cache.texture(path());
    ASSERT_TRUE(refreshed);
    EXPECT_NE(*refreshed, *plain);
    ExpectTexel(**refreshed, Green);
    ExpectTexel(**retry, Green);
    ExpectTexel(**tile, Red);
}

GPU_TEST_F(Cache, ReplacesFromMemoryThenReloadsTheImageWithoutChangingOldHandles)
{
    ASSERT_NO_FATAL_FAILURE(writeImage(Red));
    fungl::assets::Cache cache;
    const auto first = cache.texture(path(), Linear);
    auto incoming = fungl::Image::create(Texel, Blue);
    ASSERT_TRUE(first && incoming);
    const auto installed = cache.replaceTexture(path(), std::move(*incoming));
    ASSERT_TRUE(installed) << installed.error().message;
    EXPECT_EQ(cache.texture(path()), *installed);
    const auto smooth = cache.texture(path(), Linear);
    ASSERT_TRUE(smooth);
    EXPECT_NE(*first, *smooth);

    ASSERT_NO_FATAL_FAILURE(writeImage(Green));
    ASSERT_TRUE(cache.reloadImage(path()));
    const auto plain = cache.texture(path());
    const auto filtered = cache.texture(path(), Linear);
    ASSERT_TRUE(plain && filtered);
    cache.clear();
    ExpectTexel(**first, Red);
    ExpectTexel(**installed, Blue);
    ExpectTexel(**smooth, Blue);
    ExpectTexel(**plain, Green);
    ExpectTexel(**filtered, Green);
}
#endif
