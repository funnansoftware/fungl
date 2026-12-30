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

    const auto stale = original->capture();
    ASSERT_FALSE(stale);
    EXPECT_EQ(stale.error().code, fungl::ErrorCode::InvalidOperation);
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

GPU_TEST(RenderTexture, CapturesTheLastDisplayWithoutReplayingOrConsumingDraws)
{
    // Each row crosses a transfer alignment boundary by one pixel.
    constexpr fungl::Size size{.width = 65, .height = 2};
    constexpr fungl::Pixel red{.r = 255};
    constexpr fungl::Pixel blue{.b = 255};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    auto image = fungl::Image::create(size, red);
    ASSERT_TRUE(image) << image.error().message;
    auto texture = fungl::Texture::create(*image);
    ASSERT_TRUE(texture) << texture.error().message;
    const fungl::Sprite sprite{.texture = *texture};
    target->draw(sprite);
    const auto initial = target->capture();
    ASSERT_TRUE(initial) << initial.error().message;
    EXPECT_EQ(initial->size(), size);
    EXPECT_TRUE(std::ranges::all_of(initial->pixels(), [](fungl::Pixel pixel) { return pixel == fungl::Pixel{}; }));
    ASSERT_TRUE(target->display());

    // Replaying the displayed sprite would now sample blue instead of red.
    std::ranges::fill(image->pixels(), blue);
    ASSERT_TRUE(texture->update(*image));
    target->clear({.g = 1});
    target->draw(sprite);
    const auto first = target->capture();
    ASSERT_TRUE(first) << first.error().message;
    ASSERT_TRUE(target->display());

    target->draw(fungl::Sprite{.texture = target->texture()});
    ASSERT_FALSE(target->display());
    const auto second = target->capture();
    ASSERT_TRUE(second) << second.error().message;
    EXPECT_TRUE(std::ranges::equal(second->pixels(), image->pixels()));
    EXPECT_TRUE(std::ranges::all_of(first->pixels(), [red](fungl::Pixel pixel) { return pixel == red; }));
}

GPU_TEST(RenderTexture, CapturesStraightAlphaInTopDownRowsAndRoundTripsThroughPng)
{
    constexpr fungl::Size size{.width = 3, .height = 2};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    target->clear({.a = 0});
    constexpr fungl::Color orange{.r = 1, .g = 0.5F, .a = 128.0F / 255.0F};
    target->draw(fungl::Rectangle{.size = {.width = 2, .height = 1}, .color = orange});

    // Add blue without raising alpha. Clamp it on the top row and discard it at zero alpha.
    constexpr fungl::Rectangle stripe{.position = {.x = 1}, .size = {.width = 1, .height = 2}, .color = {.b = 1}};
    target->draw(stripe, {.blend = fungl::BlendMode::Additive});
    target->draw(fungl::Rectangle{.position = {.x = 2, .y = 1}, .size = {.width = 1, .height = 1}, .color = {.g = 1}});
    ASSERT_TRUE(target->display());
    const auto captured = target->capture();
    ASSERT_TRUE(captured) << captured.error().message;
    EXPECT_EQ(captured->size(), size);
    constexpr fungl::Pixel transparent{.a = 0};
    constexpr std::array expected{fungl::Pixel{.r = 255, .g = 128, .a = 128},
                                  fungl::Pixel{.r = 255, .g = 128, .b = 255, .a = 128},
                                  transparent,
                                  transparent,
                                  transparent,
                                  fungl::Pixel{.g = 255}};
    EXPECT_TRUE(std::ranges::equal(captured->pixels(), expected));

    const auto png = captured->encodePng();
    ASSERT_TRUE(png) << png.error().message;
    const auto decoded = fungl::Image::create(*png);
    ASSERT_TRUE(decoded) << decoded.error().message;
    EXPECT_EQ(decoded->size(), size);
    EXPECT_TRUE(std::ranges::equal(decoded->pixels(), captured->pixels()));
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

GPU_TEST(RenderTexture, AlternatingTargetsSampleEachOthersLatestFrame)
{
    // Each pass copies the other target and adds one column. A pass that ran too early would lose columns.
    constexpr fungl::Size size{.width = 64, .height = 2};
    auto shown = fungl::RenderTexture::create(size);
    auto next = fungl::RenderTexture::create(size);
    ASSERT_TRUE(shown && next);

    for (const auto column : std::views::iota(0, size.width))
    {
        next->draw(fungl::Sprite{.texture = shown->texture()});
        next->draw(fungl::Rectangle{.position = {.x = static_cast<float>(column)}, .size = {.width = 1, .height = size.height}});
        ASSERT_TRUE(next->display());
        std::swap(*shown, *next);
    }

    const auto last = shown->capture();
    ASSERT_TRUE(last) << last.error().message;
    constexpr fungl::Pixel white{.r = 255, .g = 255, .b = 255};
    EXPECT_TRUE(std::ranges::all_of(last->pixels(), [white](fungl::Pixel pixel) { return pixel == white; }));
}
#endif
