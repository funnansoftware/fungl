#include <SDL3/SDL_filesystem.h>

#include "Test.h"

import std;
import fungl;

namespace
{
    [[nodiscard]] auto ReadAsset(const std::filesystem::path& path) -> std::expected<std::vector<char>, fungl::Error>
    {
        std::ifstream file{path, std::ios::binary | std::ios::ate};
        const auto length = static_cast<std::streamoff>(file.tellg());

        if (length <= 0 || !std::in_range<std::size_t>(length) || !std::in_range<std::streamsize>(length))
        {
            return std::unexpected{fungl::Error{.code = fungl::ErrorCode::AssetLoadFailed, .message = "Missing or invalid packaged asset"}};
        }

        std::vector<char> bytes(static_cast<std::size_t>(length));
        file.seekg(0);

        if (!file.read(std::data(bytes), static_cast<std::streamsize>(length)))
        {
            return std::unexpected{fungl::Error{.code = fungl::ErrorCode::AssetLoadFailed, .message = "Could not read packaged asset"}};
        }

        return bytes;
    }
}

UNIT_TEST(PackagedAssets, OpensImageAndFontFromTheApplicationDirectory)
{
    const auto* directory = SDL_GetBasePath();
    ASSERT_NE(directory, nullptr) << SDL_GetError();
    const std::string_view utf8{directory};
    const auto assets = std::filesystem::path{std::u8string{std::begin(utf8), std::end(utf8)}} / "fungl-test-assets";
    ASSERT_TRUE(assets.is_absolute());
    const auto png = ReadAsset(assets / "FourPixels.png");
    ASSERT_TRUE(png) << png.error().message;
    const auto image = fungl::Image::create(std::as_bytes(std::span{*png}));
    ASSERT_TRUE(image) << image.error().message;
    EXPECT_EQ(image->size(), (fungl::Size{.width = 2, .height = 2}));
    EXPECT_EQ(image->getPixel(1, 1), (fungl::Pixel{.r = 19, .g = 79, .b = 158, .a = 64}));

    const auto ttf = ReadAsset(assets / "FunglTest.ttf");
    ASSERT_TRUE(ttf) << ttf.error().message;
    constexpr float size = 32;
    const auto font = fungl::Font::create(std::as_bytes(std::span{*ttf}), size);
    ASSERT_TRUE(font) << font.error().message;
    EXPECT_EQ(font->measure("AB"), (fungl::Size{.width = 48, .height = 32}));

    const auto absent = ReadAsset(assets / "missing.ttf");
    ASSERT_FALSE(absent);
    EXPECT_EQ(absent.error().code, fungl::ErrorCode::AssetLoadFailed);
}
