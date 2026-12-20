#include "Test.h"

import std;
import fungl;

namespace
{
    class Image : public ::testing::Test
    {
    protected:
        static constexpr std::array pixels{
            fungl::Pixel{255, 0, 0},
            fungl::Pixel{0, 255, 0, 127},
            fungl::Pixel{0, 0, 255, 0},
            fungl::Pixel{19, 79, 158, 64},
        };

        // A two-by-two PNG containing the four pixels above in row order.
        static constexpr auto png = std::to_array<unsigned char>({
            137, 80,  78,  71,  13, 10, 26,  10, 0,   0,  0,  13,  73,  72, 68,  82,  0,  0,   0,   2,   0,   0,   0,  2,   8,   6,  0,
            0,   0,   114, 182, 13, 36, 0,   0,  0,   22, 73, 68,  65,  84, 120, 156, 99, 248, 207, 192, 240, 31,  8,  235, 25,  64, 180,
            176, 255, 60,  7,   0,  56, 140, 5,  188, 31, 83, 129, 172, 0,  0,   0,   0,  73,  69,  78,  68,  174, 66, 96,  130,
        });

#ifndef __EMSCRIPTEN__
        std::filesystem::path temporaryImage_;

    private:
        auto TearDown() -> void override
        {
            if (std::empty(temporaryImage_))
            {
                return;
            }

            std::error_code error;
            std::filesystem::remove(temporaryImage_, error);
            EXPECT_FALSE(error) << error.message();
            std::filesystem::remove(temporaryImage_.parent_path(), error);
            EXPECT_FALSE(error) << error.message();
        }
#endif
    };
}

UNIT_TEST_F(Image, CopiesPixelsAndKeepsEditsLocal)
{
    auto source = pixels;
    const auto image = fungl::Image::create({2, 2}, source);
    ASSERT_TRUE(image) << image.error().message;
    source[0] = {};
    auto copy = *image;
    ASSERT_EQ(std::size(copy.pixels()), std::size(pixels));
    ASSERT_TRUE(copy.setPixel(0, 1, pixels[0]));
    EXPECT_EQ(copy.pixels()[2], pixels[0]);
    copy.pixels()[1] = pixels[3];
    const auto edited = copy.getPixel(1, 0);
    ASSERT_TRUE(edited) << edited.error().message;
    EXPECT_EQ(*edited, pixels[3]);
    EXPECT_TRUE(std::ranges::equal(image->pixels(), pixels));
}

UNIT_TEST_F(Image, RejectsOutOfBoundsReadsAndWritesWithoutChangingTheFill)
{
    auto image = fungl::Image::create({3, 2}, pixels[3]);
    ASSERT_TRUE(image) << image.error().message;

    for (const auto& [x, y] : {std::pair{-1, 1}, std::pair{3, 0}, std::pair{0, -1}, std::pair{1, 2}})
    {
        const auto read = image->getPixel(x, y);
        const auto write = image->setPixel(x, y, pixels[0]);
        ASSERT_FALSE(read);
        ASSERT_FALSE(write);
        EXPECT_EQ(read.error().code, fungl::ErrorCode::InvalidImage);
        EXPECT_EQ(write.error().code, fungl::ErrorCode::InvalidImage);
    }

    EXPECT_EQ(std::size(image->pixels()), 6u);
    EXPECT_TRUE(std::ranges::all_of(image->pixels(), [](fungl::Pixel pixel) { return pixel == pixels[3]; }));
}

UNIT_TEST_F(Image, RejectsInvalidSizesAndPixelCounts)
{
    constexpr int maximum = std::numeric_limits<int>::max();

    for (const auto size : {fungl::Size{0, 1}, fungl::Size{1, -1}, fungl::Size{maximum, maximum}})
    {
        const auto image = fungl::Image::create(size);
        ASSERT_FALSE(image);
        EXPECT_EQ(image.error().code, fungl::ErrorCode::InvalidImage);
    }

    for (const auto size : {fungl::Size{1, 1}, fungl::Size{3, 2}})
    {
        const auto image = fungl::Image::create(size, pixels);
        ASSERT_FALSE(image);
        EXPECT_EQ(image.error().code, fungl::ErrorCode::InvalidImage);
    }
}

UNIT_TEST_F(Image, RejectsInvalidDataThenDecodesPngWithStraightAlpha)
{
    const auto encoded = std::as_bytes(std::span{png});

    for (const auto bytes : {encoded.first(0), encoded.first(4)})
    {
        const auto failed = fungl::Image::create(bytes);
        ASSERT_FALSE(failed);
        EXPECT_EQ(failed.error().code, fungl::ErrorCode::ImageLoadFailed);
        EXPECT_FALSE(std::empty(failed.error().message));
    }

    const auto image = fungl::Image::create(encoded);
    ASSERT_TRUE(image) << image.error().message;
    EXPECT_EQ(image->size().width, 2);
    EXPECT_EQ(image->size().height, 2);
    EXPECT_TRUE(std::ranges::equal(image->pixels(), pixels));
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
    ASSERT_EQ(std::size(image->pixels()), 1u);
    EXPECT_EQ(image->pixels()[0], (fungl::Pixel{128, 128, 128, 255}));
}

UNIT_TEST_F(Image, PngRoundTripPreservesRgbEvenWithZeroAlpha)
{
    const auto source = fungl::Image::create({2, 2}, pixels);
    ASSERT_TRUE(source) << source.error().message;
    const auto encoded = source->encodePng();
    ASSERT_TRUE(encoded) << encoded.error().message;
    EXPECT_TRUE(std::ranges::equal(source->pixels(), pixels));
    const auto signature = std::as_bytes(std::span{png}).first(8);
    ASSERT_GE(std::size(*encoded), std::size(signature));
    EXPECT_TRUE(std::ranges::equal(std::span{*encoded}.first(std::size(signature)), signature));
    const auto image = fungl::Image::create(*encoded);
    ASSERT_TRUE(image) << image.error().message;
    EXPECT_EQ(image->size().width, 2);
    EXPECT_EQ(image->size().height, 2);
    EXPECT_TRUE(std::ranges::equal(image->pixels(), pixels));
}

UNIT_TEST_F(Image, ReportsPngErrorsForInvalidPathAndMovedFromImage)
{
    auto source = fungl::Image::create({2, 2}, pixels);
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
    auto source = fungl::Image::create({2, 2}, pixels);
    ASSERT_TRUE(source) << source.error().message;
    const auto directory = std::filesystem::temp_directory_path() / ("fungl-" + std::to_string(std::random_device{}()));
    auto path = directory / u8"F\u00FCngl.png";
    ASSERT_TRUE(std::filesystem::create_directory(directory));
    temporaryImage_ = std::move(path);
    const auto saved = source->savePng(temporaryImage_);
    ASSERT_TRUE(saved) << saved.error().message;

    // Failing to encode a moved-from image must leave the existing file intact.
    const auto original = std::move(*source);
    const auto failed = source->savePng(temporaryImage_);
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, fungl::ErrorCode::ImageSaveFailed);

    const auto image = fungl::Image::create(temporaryImage_);
    ASSERT_TRUE(image) << image.error().message;
    EXPECT_TRUE(std::ranges::equal(image->pixels(), original.pixels()));
}
#endif
