#include "Test.h"

import std;
import fungl;

#include "support/ExpectVertex.h"

namespace
{
    static_assert(fungl::Drawable<fungl::Sprite>);
    static_assert(!fungl::Drawable<fungl::Image>);
    static_assert(!fungl::Drawable<fungl::Texture>);

    class Sprite : public ::testing::Test
    {
    protected:
        fungl::DrawList list_;
        std::optional<fungl::Texture> texture_;

    private:
        auto SetUp() -> void override
        {
            const auto image = fungl::Image::create(fungl::Size{7, 3});
            ASSERT_TRUE(image) << image.error().message;
            auto texture = fungl::Texture::create(*image);
            ASSERT_TRUE(texture) << texture.error().message;
            texture_.emplace(std::move(*texture));
        }
    };
}

GPU_TEST_F(Sprite, CapturesNativeSizeCropAndTintInDrawOrder)
{
    fungl::Sprite sprite{.texture = *texture_};
    list_.draw(sprite);
    sprite.position = {-1.5f, 4};
    sprite.source = {4, 1, 3, 2};
    sprite.color = {1, 0.5f, 0, 0.25f};
    list_.draw(sprite);
    sprite.size = {12, 6};
    list_.draw(sprite);

    const auto triangles = list_.triangles();
    ASSERT_EQ(std::size(triangles), 6u);
    test::expectVertex(triangles[0][2], {7, 3});
    test::expectVertex(triangles[2][0], {-1.5f, 4, sprite.color});
    test::expectVertex(triangles[2][2], {1.5f, 6, sprite.color});
    test::expectVertex(triangles[4][2], {10.5f, 10, sprite.color});
    EXPECT_FLOAT_EQ(triangles[4][0].texCoord.x, 4);
    EXPECT_FLOAT_EQ(triangles[4][0].texCoord.y, 1);
    EXPECT_FLOAT_EQ(triangles[4][2].texCoord.x, 7);
    EXPECT_FLOAT_EQ(triangles[4][2].texCoord.y, 3);
    list_.clear();
    EXPECT_TRUE(std::empty(list_.triangles()));
}

GPU_TEST_F(Sprite, RotatesAboutTheDestinationOriginAndFlipsOnlyTheSource)
{
    fungl::Sprite sprite{
        .texture = *texture_,
        .position = {40, 50},
        .size = {12, 8},
        .source = {1, 1, 4, 2},
        .origin = {3, 2},
        .flipY = true,
    };

    list_.draw(sprite);
    sprite.rotation = 90;
    sprite.flipX = true;
    list_.draw(sprite);
    sprite.rotation = -90;
    list_.draw(sprite);

    const auto triangles = list_.triangles();
    ASSERT_EQ(std::size(triangles), 6u);
    test::expectVertex(triangles[0][0], {37, 48});
    EXPECT_FLOAT_EQ(triangles[0][0].texCoord.x, 1);
    EXPECT_FLOAT_EQ(triangles[0][0].texCoord.y, 3);
    test::expectVertex(triangles[2][0], {42, 47});
    test::expectVertex(triangles[2][1], {42, 59});
    test::expectVertex(triangles[2][2], {34, 59});
    test::expectVertex(triangles[3][2], {34, 47});
    EXPECT_FLOAT_EQ(triangles[2][0].texCoord.x, 5);
    EXPECT_FLOAT_EQ(triangles[2][0].texCoord.y, 3);
    EXPECT_FLOAT_EQ(triangles[2][2].texCoord.x, 1);
    EXPECT_FLOAT_EQ(triangles[2][2].texCoord.y, 1);
    test::expectVertex(triangles[4][0], {38, 53});
    test::expectVertex(triangles[4][2], {46, 41});
}

GPU_TEST_F(Sprite, IgnoresInvalidBoundsAndMovedFromTextures)
{
    constexpr auto maximum = std::numeric_limits<int>::max();
    constexpr std::array invalidSources{
        fungl::TextureRect{-1, 0, 1, 1}, fungl::TextureRect{0, -1, 1, 1}, fungl::TextureRect{0, 0, 0, 1},
        fungl::TextureRect{6, 1, 2, 1},  fungl::TextureRect{0, 2, 1, 2},  fungl::TextureRect{maximum, 1, maximum, 1},
    };

    for (const auto rect : invalidSources)
    {
        list_.draw(fungl::Sprite{.texture = *texture_, .source = rect});
    }

    list_.draw(fungl::Sprite{.texture = *texture_, .size = {0, 1}});
    list_.draw(fungl::Sprite{.texture = *texture_, .size = {-1, 1}});
    list_.draw(fungl::Sprite{.texture = *texture_, .rotation = std::numeric_limits<float>::quiet_NaN()});
    list_.draw(fungl::Sprite{.texture = *texture_, .origin = {0, std::numeric_limits<float>::infinity()}});
    auto valid = std::move(*texture_);
    list_.draw(fungl::Sprite{.texture = *texture_});
    EXPECT_TRUE(std::empty(list_.triangles()));
    list_.draw(fungl::Sprite{.texture = valid});
    EXPECT_EQ(std::size(list_.triangles()), 2u);
}
