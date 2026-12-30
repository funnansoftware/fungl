#include "Test.h"

import std;
import fungl;

#include "support/ExpectVertex.h"

namespace
{
    static_assert(fungl::Drawable<fungl::Sprite>);
    static_assert(!fungl::Drawable<fungl::Image>);
    static_assert(!fungl::Drawable<fungl::Texture>);

    [[nodiscard]] auto MakeTexture() -> std::expected<fungl::Texture, fungl::Error>
    {
        constexpr fungl::Size size{.width = 7, .height = 3};
        return fungl::Image::create(size).and_then([](const fungl::Image& image) { return fungl::Texture::create(image); });
    }
}

GPU_TEST(Sprite, CapturesNativeSizeCropAndTintInDrawOrder)
{
    const auto texture = MakeTexture();
    ASSERT_TRUE(texture) << texture.error().message;
    fungl::DrawList list;
    fungl::Sprite sprite{.texture = *texture};
    list.draw(sprite);

    constexpr fungl::Point offset{.x = -1.5F, .y = 4};
    constexpr fungl::Color tint{.r = 1, .g = 0.5F, .b = 0, .a = 0.25F};
    constexpr fungl::Size scaledSize{.width = 12, .height = 6};
    sprite.position = offset;
    sprite.source = {.x = 4, .y = 1, .width = 3, .height = 2};
    sprite.color = tint;
    list.draw(sprite);
    sprite.size = scaledSize;
    list.draw(sprite);

    const auto triangles = list.triangles();
    ASSERT_EQ(std::size(triangles), 6U);
    const auto& native = triangles.front();
    const auto& cropped = triangles.subspan<2>().front();
    const auto& scaled = triangles.last<2>().front();
    constexpr fungl::Vertex nativeCorner{.x = 7, .y = 3};
    constexpr fungl::Vertex cropCorner{.x = 1.5F, .y = 6, .color = tint};
    constexpr fungl::Vertex scaledCorner{.x = 10.5F, .y = 10, .color = tint};
    test::ExpectVertex(native.back(), nativeCorner);
    test::ExpectVertex(cropped.front(), {.x = offset.x, .y = offset.y, .color = tint});
    test::ExpectVertex(cropped.back(), cropCorner);
    test::ExpectVertex(scaled.back(), scaledCorner);
    EXPECT_FLOAT_EQ(scaled.front().texCoord.x, 4);
    EXPECT_FLOAT_EQ(scaled.front().texCoord.y, 1);
    EXPECT_FLOAT_EQ(scaled.back().texCoord.x, 7);
    EXPECT_FLOAT_EQ(scaled.back().texCoord.y, 3);
    list.clear();
    EXPECT_TRUE(std::empty(list.triangles()));
}

GPU_TEST(Sprite, RotatesAboutTheDestinationOriginAndFlipsOnlyTheSource)
{
    const auto texture = MakeTexture();
    ASSERT_TRUE(texture) << texture.error().message;
    fungl::DrawList list;
    constexpr fungl::Point position{.x = 40, .y = 50};
    constexpr fungl::Size size{.width = 12, .height = 8};
    constexpr float quarterTurn = 90;
    fungl::Sprite sprite{
        .texture = *texture,
        .position = position,
        .size = size,
        .source = {.x = 1, .y = 1, .width = 4, .height = 2},
        .origin = {.x = 3, .y = 2},
        .flipY = true,
    };

    list.draw(sprite);
    sprite.rotation = quarterTurn;
    sprite.flipX = true;
    list.draw(sprite);
    sprite.rotation = -quarterTurn;
    list.draw(sprite);

    const auto triangles = list.triangles();
    ASSERT_EQ(std::size(triangles), 6U);
    const auto& unrotated = triangles.front().front();
    constexpr fungl::Vertex initialCorner{.x = 37, .y = 48};
    test::ExpectVertex(unrotated, initialCorner);
    EXPECT_FLOAT_EQ(unrotated.texCoord.x, 1);
    EXPECT_FLOAT_EQ(unrotated.texCoord.y, 3);

    const auto clockwise = triangles.subspan<2, 2>();
    const auto& [a, b, c] = clockwise.front();
    constexpr fungl::Vertex topRight{.x = 42, .y = 47};
    constexpr fungl::Vertex bottomRight{.x = 42, .y = 59};
    constexpr fungl::Vertex bottomLeft{.x = 34, .y = 59};
    constexpr fungl::Vertex topLeft{.x = 34, .y = 47};
    test::ExpectVertex(a, topRight);
    test::ExpectVertex(b, bottomRight);
    test::ExpectVertex(c, bottomLeft);
    test::ExpectVertex(clockwise.back().back(), topLeft);
    EXPECT_FLOAT_EQ(a.texCoord.x, 5);
    EXPECT_FLOAT_EQ(a.texCoord.y, 3);
    EXPECT_FLOAT_EQ(c.texCoord.x, 1);
    EXPECT_FLOAT_EQ(c.texCoord.y, 1);

    const auto& counterclockwise = triangles.last<2>().front();
    constexpr fungl::Vertex lowerCorner{.x = 38, .y = 53};
    constexpr fungl::Vertex upperCorner{.x = 46, .y = 41};
    test::ExpectVertex(counterclockwise.front(), lowerCorner);
    test::ExpectVertex(counterclockwise.back(), upperCorner);
}

GPU_TEST(Sprite, IgnoresInvalidBoundsAndMovedFromTextures)
{
    auto texture = MakeTexture();
    ASSERT_TRUE(texture) << texture.error().message;
    fungl::DrawList list;
    constexpr auto maximum = std::numeric_limits<int>::max();
    constexpr std::array invalidSources{
        fungl::TextureRect{.x = -1, .y = 0, .width = 1, .height = 1}, fungl::TextureRect{.x = 0, .y = -1, .width = 1, .height = 1},
        fungl::TextureRect{.x = 0, .y = 0, .width = 0, .height = 1},  fungl::TextureRect{.x = 6, .y = 1, .width = 2, .height = 1},
        fungl::TextureRect{.x = 0, .y = 2, .width = 1, .height = 2},  fungl::TextureRect{.x = maximum, .y = 1, .width = maximum, .height = 1},
    };

    for (const auto rect : invalidSources)
    {
        list.draw(fungl::Sprite{.texture = *texture, .source = rect});
    }

    list.draw(fungl::Sprite{.texture = *texture, .size = {.width = 0, .height = 1}});
    list.draw(fungl::Sprite{.texture = *texture, .size = {.width = -1, .height = 1}});
    list.draw(fungl::Sprite{.texture = *texture, .rotation = std::numeric_limits<float>::quiet_NaN()});
    list.draw(fungl::Sprite{.texture = *texture, .origin = {.x = 0, .y = std::numeric_limits<float>::infinity()}});
    auto valid = std::move(*texture);
    list.draw(fungl::Sprite{.texture = *texture});
    EXPECT_TRUE(std::empty(list.triangles()));
    list.draw(fungl::Sprite{.texture = valid});
    EXPECT_EQ(std::size(list.triangles()), 2U);
}

GPU_TEST(Sprite, AcceptsRegionsBeyondARepeatingTexture)
{
    const auto image = fungl::Image::create({.width = 64, .height = 3});
    ASSERT_TRUE(image) << image.error().message;
    const auto repeating = fungl::Texture::create(*image, {.wrap = fungl::TextureWrap::Repeat});
    const auto clamped = fungl::Texture::create(*image);
    ASSERT_TRUE(repeating && clamped);
    constexpr std::array sources{
        fungl::TextureRect{.x = 32, .y = 1, .width = 640, .height = 36},
        fungl::TextureRect{.x = -100, .y = -7, .width = 10, .height = 2},
    };
    fungl::DrawList list;

    for (const auto rect : sources)
    {
        list.draw(fungl::Sprite{.texture = *clamped, .source = rect});
    }

    EXPECT_TRUE(std::empty(list.triangles()));

    for (const auto rect : sources)
    {
        list.draw(fungl::Sprite{.texture = *repeating, .source = rect});
    }

    const auto triangles = list.triangles();
    ASSERT_EQ(std::size(triangles), 4U);

    for (auto&& [rect, i] : std::views::zip(sources, std::views::iota(0UZ)))
    {
        const auto& first = triangles[2 * i].front();
        const auto& corner = triangles[(2 * i) + 1].front();
        const auto& opposite = triangles[2 * i][2];
        // Whole tiles are dropped from the offset.
        const auto x = rect.x % 64;
        const auto y = rect.y % 3;
        EXPECT_FLOAT_EQ(first.texCoord.x, static_cast<float>(x));
        EXPECT_FLOAT_EQ(first.texCoord.y, static_cast<float>(y));
        EXPECT_FLOAT_EQ(corner.texCoord.x, static_cast<float>(x));
        EXPECT_FLOAT_EQ(opposite.texCoord.x, static_cast<float>(x + rect.width));
        EXPECT_FLOAT_EQ(opposite.texCoord.y, static_cast<float>(y + rect.height));
    }

    // Flipping reverses the sampling direction of the whole region.
    list.clear();
    list.draw(fungl::Sprite{.texture = *repeating, .source = sources.back(), .flipX = true});
    ASSERT_EQ(std::size(list.triangles()), 2U);
    EXPECT_FLOAT_EQ(list.triangles().front().front().texCoord.x, -26);
    EXPECT_FLOAT_EQ(list.triangles().front()[2].texCoord.x, -36);

    // Invalid extents and unrepresentable corners still draw nothing.
    list.clear();
    constexpr auto maximum = std::numeric_limits<int>::max();
    list.draw(fungl::Sprite{.texture = *repeating, .source = {.x = 0, .y = 0, .width = 0, .height = 1}});
    list.draw(fungl::Sprite{.texture = *repeating, .source = {.x = 0, .y = 0, .width = 1, .height = -1}});
    list.draw(fungl::Sprite{.texture = *repeating, .source = {.x = maximum, .y = 0, .width = 1, .height = 1}});
    list.draw(fungl::Sprite{.texture = *repeating, .source = {.x = 0, .y = maximum, .width = 1, .height = 1}});
    EXPECT_TRUE(std::empty(list.triangles()));
}
