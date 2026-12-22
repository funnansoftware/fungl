#include "Test.h"

import std;
import fungl;

namespace
{
    class Image : public ::testing::Test
    {
    protected:
        static constexpr std::array Pixels{
            fungl::Pixel{.r = 255, .g = 0, .b = 0},
            fungl::Pixel{.r = 0, .g = 255, .b = 0, .a = 127},
            fungl::Pixel{.r = 0, .g = 0, .b = 255, .a = 0},
            fungl::Pixel{.r = 19, .g = 79, .b = 158, .a = 64},
        };

        // A two-by-two PNG containing the four pixels above in row order.
        static constexpr auto Png = std::to_array<unsigned char>({
            137, 80,  78,  71,  13, 10, 26,  10, 0,   0,  0,  13,  73,  72, 68,  82,  0,  0,   0,   2,   0,   0,   0,  2,   8,   6,  0,
            0,   0,   114, 182, 13, 36, 0,   0,  0,   22, 73, 68,  65,  84, 120, 156, 99, 248, 207, 192, 240, 31,  8,  235, 25,  64, 180,
            176, 255, 60,  7,   0,  56, 140, 5,  188, 31, 83, 129, 172, 0,  0,   0,   0,  73,  69,  78,  68,  174, 66, 96,  130,
        });

        static auto expectInvalidImage(const std::expected<fungl::Image, fungl::Error>& image) -> void
        {
            ASSERT_FALSE(image);
            EXPECT_EQ(image.error().code, fungl::ErrorCode::InvalidImage);
        }

        static auto expectLoadFailure(std::span<const std::byte> bytes) -> void
        {
            const auto failed = fungl::Image::create(bytes);
            ASSERT_FALSE(failed);
            EXPECT_EQ(failed.error().code, fungl::ErrorCode::ImageLoadFailed);
            EXPECT_FALSE(std::empty(failed.error().message));
        }

#ifndef __EMSCRIPTEN__
        auto prepareTemporaryImage() -> void
        {
            const auto directory = std::filesystem::temp_directory_path() / ("fungl-" + std::to_string(std::random_device{}()));
            auto path = directory / u8"F\u00FCngl.png";
            ASSERT_TRUE(std::filesystem::create_directory(directory));
            temporaryImage_ = std::move(path);
        }

        [[nodiscard]] auto temporaryImage() const -> const std::filesystem::path&
        {
            return temporaryImage_;
        }

        auto TearDown() -> void override
        {
            if (std::empty(temporaryImage_))
            {
                return;
            }

            std::error_code error;

            // Saving can fail before the file is created.
            if (!std::filesystem::remove(temporaryImage_, error))
            {
                EXPECT_FALSE(error) << error.message();
            }

            if (!std::filesystem::remove(temporaryImage_.parent_path(), error))
            {
                EXPECT_FALSE(error) << error.message();
            }
        }

    private:
        std::filesystem::path temporaryImage_;
#endif
    };
}

UNIT_TEST_F(Image, CopiesPixelsAndKeepsEditsLocal)
{
    auto source = Pixels;
    const auto image = fungl::Image::create({.width = 2, .height = 2}, source);
    ASSERT_TRUE(image) << image.error().message;
    source.front() = {};
    auto copy = *image;
    ASSERT_EQ(std::size(copy.pixels()), std::size(Pixels));
    ASSERT_TRUE(copy.setPixel(0, 1, Pixels.front()));
    EXPECT_EQ(copy.pixels().last<2>().front(), Pixels.front());
    copy.pixels().first<2>().back() = Pixels.back();
    const auto edited = copy.getPixel(1, 0);
    ASSERT_TRUE(edited) << edited.error().message;
    EXPECT_EQ(*edited, Pixels.back());
    EXPECT_TRUE(std::ranges::equal(image->pixels(), Pixels));
}

UNIT_TEST_F(Image, RejectsOutOfBoundsReadsAndWritesWithoutChangingTheFill)
{
    auto image = fungl::Image::create({.width = 3, .height = 2}, Pixels.back());
    ASSERT_TRUE(image) << image.error().message;

    for (const auto& [x, y] : {std::pair{-1, 1}, std::pair{3, 0}, std::pair{0, -1}, std::pair{1, 2}})
    {
        const auto read = image->getPixel(x, y);
        const auto write = image->setPixel(x, y, Pixels.front());
        ASSERT_FALSE(read);
        ASSERT_FALSE(write);
        EXPECT_EQ(read.error().code, fungl::ErrorCode::InvalidImage);
        EXPECT_EQ(write.error().code, fungl::ErrorCode::InvalidImage);
    }

    EXPECT_EQ(std::size(image->pixels()), 6U);
    EXPECT_TRUE(std::ranges::all_of(image->pixels(), [](fungl::Pixel pixel) { return pixel == Pixels.back(); }));
}

UNIT_TEST_F(Image, ReadsBracesAsASizeAndTextAsAPath)
{
    // Leave out the member names because only that form was ambiguous.
    // NOLINTNEXTLINE(modernize-use-designated-initializers)
    const auto image = fungl::Image::create({3, 2});
    ASSERT_TRUE(image) << image.error().message;
    EXPECT_EQ(image->size(), (fungl::Size{.width = 3, .height = 2}));

    const auto missing = fungl::Image::create("missing-image.png");
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, fungl::ErrorCode::ImageLoadFailed);
}

UNIT_TEST_F(Image, RejectsInvalidSizesAndPixelCounts)
{
    constexpr int maximum = std::numeric_limits<int>::max();

    for (const auto size :
         {fungl::Size{.width = 0, .height = 1}, fungl::Size{.width = 1, .height = -1}, fungl::Size{.width = maximum, .height = maximum}})
    {
        expectInvalidImage(fungl::Image::create(size));
    }

    for (const auto size : {fungl::Size{.width = 1, .height = 1}, fungl::Size{.width = 3, .height = 2}})
    {
        expectInvalidImage(fungl::Image::create(size, Pixels));
    }
}

UNIT_TEST_F(Image, RejectsInvalidDataThenDecodesPngWithStraightAlpha)
{
    const auto encoded = std::as_bytes(std::span{Png});

    for (const auto bytes : {encoded.first(0), encoded.first(4)})
    {
        expectLoadFailure(bytes);
    }

    const auto image = fungl::Image::create(encoded);
    ASSERT_TRUE(image) << image.error().message;
    EXPECT_EQ(image->size(), (fungl::Size{.width = 2, .height = 2}));
    EXPECT_TRUE(std::ranges::equal(image->pixels(), Pixels));
}

UNIT_TEST_F(Image, DecodesGrayscaleJpegAsOpaqueRgba)
{
    // A single middle-gray sample encoded as a JPEG block with zero coefficients.
    constexpr auto jpeg = std::to_array<unsigned char>({
        255, 216, 255, 219, 0,  67, 0, 1, 1, 1, 1, 1, 1,  1, 1,   1,   1, 1,  1, 1,   1,   1, 1, 1, 1, 1, 1, 1,  1, 1,  1,   1,   1, 1, 1,
        1,   1,   1,   1,   1,  1,  1, 1, 1, 1, 1, 1, 1,  1, 1,   1,   1, 1,  1, 1,   1,   1, 1, 1, 1, 1, 1, 1,  1, 1,  1,   1,   1, 1, 1,
        1,   255, 192, 0,   11, 8,  0, 1, 0, 1, 1, 1, 17, 0, 255, 196, 0, 38, 0, 1,   0,   0, 0, 0, 0, 0, 0, 0,  0, 0,  0,   0,   0, 0, 0,
        0,   16,  1,   0,   0,  0,  0, 0, 0, 0, 0, 0, 0,  0, 0,   0,   0, 0,  0, 255, 218, 0, 8, 1, 1, 0, 0, 63, 0, 63, 255, 217,
    });
    const auto image = fungl::Image::create(std::as_bytes(std::span{jpeg}));
    ASSERT_TRUE(image) << image.error().message;
    ASSERT_EQ(std::size(image->pixels()), 1U);
    EXPECT_EQ(image->pixels().front(), (fungl::Pixel{.r = 128, .g = 128, .b = 128, .a = 255}));
}

UNIT_TEST_F(Image, PngRoundTripPreservesRgbEvenWithZeroAlpha)
{
    const auto source = fungl::Image::create({.width = 2, .height = 2}, Pixels);
    ASSERT_TRUE(source) << source.error().message;
    const auto encoded = source->encodePng();
    ASSERT_TRUE(encoded) << encoded.error().message;
    EXPECT_TRUE(std::ranges::equal(source->pixels(), Pixels));
    const auto signature = std::as_bytes(std::span{Png}).first(8);
    ASSERT_GE(std::size(*encoded), std::size(signature));
    EXPECT_TRUE(std::ranges::equal(std::span{*encoded}.first(std::size(signature)), signature));
    const auto image = fungl::Image::create(*encoded);
    ASSERT_TRUE(image) << image.error().message;
    EXPECT_EQ(image->size(), (fungl::Size{.width = 2, .height = 2}));
    EXPECT_TRUE(std::ranges::equal(image->pixels(), Pixels));
}

UNIT_TEST_F(Image, ReportsPngErrorsForInvalidPathAndMovedFromImage)
{
    auto source = fungl::Image::create({.width = 2, .height = 2}, Pixels);
    ASSERT_TRUE(source) << source.error().message;
    const auto image = std::move(*source);
    const auto saved = image.savePng(std::filesystem::path{});
    ASSERT_FALSE(saved);
    EXPECT_EQ(saved.error().code, fungl::ErrorCode::ImageSaveFailed);
    const auto encoded = source->encodePng();
    ASSERT_FALSE(encoded);
    EXPECT_EQ(encoded.error().code, fungl::ErrorCode::ImageSaveFailed);
}

#ifndef __EMSCRIPTEN__
UNIT_TEST_F(Image, SavesAndLoadsPngAtUnicodePath)
{
    auto source = fungl::Image::create({.width = 2, .height = 2}, Pixels);
    ASSERT_TRUE(source) << source.error().message;
    ASSERT_NO_FATAL_FAILURE(prepareTemporaryImage());
    const auto& path = temporaryImage();
    const auto saved = source->savePng(path);
    ASSERT_TRUE(saved) << saved.error().message;

    // Failing to encode a moved-from image must leave the existing file intact.
    const auto original = std::move(*source);
    const auto failed = source->savePng(path);
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, fungl::ErrorCode::ImageSaveFailed);

    const auto image = fungl::Image::create(path);
    ASSERT_TRUE(image) << image.error().message;
    EXPECT_TRUE(std::ranges::equal(image->pixels(), original.pixels()));
}
#endif
