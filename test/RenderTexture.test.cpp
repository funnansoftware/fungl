#include "Test.h"

import std;
import fungl;

namespace
{
    static_assert(std::derived_from<fungl::RenderWindow, fungl::RenderTarget>);
    static_assert(std::derived_from<fungl::RenderTexture, fungl::RenderTarget>);
    static_assert(std::movable<fungl::RenderTexture> && !std::copy_constructible<fungl::RenderTexture>);
    static_assert(!std::default_initializable<fungl::RenderTexture>);
}

UNIT_TEST(RenderTexture, RejectsInvalidDimensionsBeforeInitializingVideo)
{
    constexpr auto oversized = std::numeric_limits<int>::max();
    constexpr std::array invalidSizes{
        fungl::Size{.width = 0, .height = 8},  fungl::Size{.width = 8, .height = 0},         fungl::Size{.width = -1, .height = 8},
        fungl::Size{.width = 8, .height = -1}, fungl::Size{.width = oversized, .height = 1}, fungl::Size{.width = 1, .height = oversized},
    };

    for (const auto size : invalidSizes)
    {
        const auto rejected = fungl::RenderTexture::create(size);
        ASSERT_FALSE(rejected);
        EXPECT_EQ(rejected.error().code, fungl::ErrorCode::TextureCreationFailed);
        EXPECT_FALSE(std::empty(rejected.error().message));
    }
}

UNIT_TEST(RenderTexture, RejectsUnknownFilterAndWrapBeforeInitializingVideo)
{
    constexpr std::uint8_t unknown = 7;
    constexpr fungl::Size size{.width = 8, .height = 8};

    for (const auto options : {fungl::TextureOptions{.filter = std::bit_cast<fungl::TextureFilter>(unknown)},
                               fungl::TextureOptions{.wrap = std::bit_cast<fungl::TextureWrap>(unknown)}})
    {
        const auto rejected = fungl::RenderTexture::create(size, options);
        ASSERT_FALSE(rejected);
        EXPECT_EQ(rejected.error().code, fungl::ErrorCode::TextureCreationFailed);
    }
}

#ifndef __EMSCRIPTEN__
GPU_TEST(RenderTexture, ScopeFollowsMovesWithoutAnOpenWindow)
{
    constexpr fungl::Size size{.width = 17, .height = 11};
    constexpr fungl::TextureOptions options{.filter = fungl::TextureFilter::Linear, .wrap = fungl::TextureWrap::Repeat};
    auto original = fungl::RenderTexture::create(size, options);
    ASSERT_TRUE(original) << original.error().message;
    auto replacement = fungl::RenderTexture::create({.width = 4, .height = 4});
    ASSERT_TRUE(replacement) << replacement.error().message;

    {
        constexpr fungl::Viewport pane{.position = {.x = 2, .y = 1}, .size = {.width = 5, .height = 3}};
        const fungl::RenderScope scope{*original, {.viewport = pane}};
        auto moved = std::move(*original);
        *replacement = std::move(moved);
        const auto mapping = replacement->viewMapping();
        ASSERT_TRUE(mapping) << mapping.error().message;
        EXPECT_EQ(mapping->size(), pane.size);
        EXPECT_EQ(mapping->toLocal(pane.position, size), fungl::Point{});
    }

    const auto dimensions = replacement->size();
    ASSERT_TRUE(dimensions) << dimensions.error().message;
    EXPECT_EQ(*dimensions, size);
    EXPECT_EQ(replacement->texture().size(), size);
    EXPECT_EQ(replacement->texture().options(), options);
    const auto root = replacement->viewMapping();
    ASSERT_TRUE(root) << root.error().message;
    EXPECT_EQ(root->size(), size);
    replacement->clear();
    const auto displayed = replacement->display();
    EXPECT_TRUE(displayed) << displayed.error().message;
}

GPU_TEST(RenderTexture, ATextureCopyCannotOverwriteTheTarget)
{
    constexpr fungl::Size size{.width = 17, .height = 11};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    auto copy = target->texture();
    const auto image = fungl::Image::create(size);
    ASSERT_TRUE(image) << image.error().message;
    const auto rejected = copy.update(*image);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, fungl::ErrorCode::InvalidOperation);
    const auto partial = copy.update(*image, {.width = 1, .height = 1});
    ASSERT_FALSE(partial);
    EXPECT_EQ(partial.error().code, fungl::ErrorCode::InvalidOperation);
}

GPU_TEST(RenderTexture, RejectsSamplingItsOwnOutputAndRecovers)
{
    constexpr fungl::Size size{.width = 16, .height = 8};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    const fungl::Sprite sprite{.texture = target->texture()};
    fungl::RenderList list;
    std::ignore = list.add(sprite);

    const auto expectRejection = [&](const auto& source)
    {
        target->draw(source);
        const auto rejected = target->display();
        ASSERT_FALSE(rejected);
        EXPECT_EQ(rejected.error().code, fungl::ErrorCode::InvalidOperation);
        EXPECT_FALSE(std::empty(rejected.error().message));

        // The rejected frame must be consumed even without an intervening clear.
        target->draw(fungl::Rectangle{.size = sprite.texture.size()});
        const auto recovered = target->display();
        ASSERT_TRUE(recovered) << recovered.error().message;
    };

    ASSERT_NO_FATAL_FAILURE(expectRejection(sprite));
    ASSERT_NO_FATAL_FAILURE(expectRejection(list));

    fungl::Text invalid;
    invalid.scale = 0;
    target->draw(sprite);
    target->draw(invalid);
    const auto immediate = target->display();
    ASSERT_FALSE(immediate);
    EXPECT_EQ(immediate.error().code, fungl::ErrorCode::InvalidOperation);

    std::ignore = list.add(invalid);
    ASSERT_NO_FATAL_FAILURE(expectRejection(list));
    list.clear();
    std::ignore = list.add(invalid);
    std::ignore = list.add(sprite);
    target->draw(list);
    const auto earlier = target->display();
    ASSERT_FALSE(earlier);
    EXPECT_EQ(earlier.error().code, fungl::ErrorCode::TextRenderingFailed);
}
#endif
