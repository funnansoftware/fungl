#include "Test.h"

import std;
import fungl;

#include "support/Effect.h"
#include "support/WindowTestAccess.h"

namespace
{
    constexpr fungl::Pixel Red{.r = 255};
    constexpr fungl::Pixel Green{.g = 255};
    constexpr fungl::Pixel Blue{.b = 255};
    constexpr fungl::Pixel White{.r = 255, .g = 255, .b = 255};

    auto DrawLayer(fungl::RenderTarget& target, const fungl::RenderList& layer) -> void
    {
        target.draw(layer);
        const auto displayed = target.display();
        ASSERT_TRUE(displayed) << displayed.error().message;
    }

    auto ExpectPixel(const fungl::Image& image, int x, int y, fungl::Pixel expected, int tolerance = 0) -> void
    {
        SCOPED_TRACE(std::format("pixel ({}, {})", x, y));
        const auto actual = image.getPixel(x, y);
        ASSERT_TRUE(actual) << actual.error().message;
        EXPECT_NEAR(actual->r, expected.r, tolerance);
        EXPECT_NEAR(actual->g, expected.g, tolerance);
        EXPECT_NEAR(actual->b, expected.b, tolerance);
        EXPECT_NEAR(actual->a, expected.a, tolerance);
    }

    auto SaveOnFailure(const fungl::Image& image, const std::filesystem::path& file) -> void
    {
        if (::testing::Test::HasFailure())
        {
            const auto saved = image.savePng(file);
            EXPECT_TRUE(saved) << saved.error().message;
        }
    }
}

GPU_TEST(RenderTextureRendering, RetainedSpriteSeesNewFramesAndOutlivesItsTarget)
{
    constexpr fungl::Size size{.width = 17, .height = 11};
    constexpr int paneX = 2;
    constexpr int paneY = 1;
    constexpr fungl::Viewport pane{.position = {.x = paneX, .y = paneY}, .size = {.width = 5, .height = 3}};
    auto window = fungl::RenderWindow::create();
    ASSERT_TRUE(window) << window.error().message;
    fungl::RenderList sprites;

    {
        auto target = fungl::RenderTexture::create(size);
        ASSERT_TRUE(target) << target.error().message;
        std::ignore = sprites.add(fungl::Sprite{.texture = target->texture()});

        constexpr fungl::Size tileSize{.width = 6, .height = 4};
        constexpr fungl::Point bottomRight{.x = static_cast<float>(size.width - tileSize.width),
                                           .y = static_cast<float>(size.height - tileSize.height)};
        auto tile = fungl::RenderTexture::create(tileSize);
        ASSERT_TRUE(tile) << tile.error().message;
        tile->clear({.g = 1});
        ASSERT_TRUE(tile->display());
        target->clear({.b = 1});
        target->draw(fungl::Sprite{.texture = tile->texture(), .position = bottomRight});

        {
            const auto effect = test::CreateEffect(*target, true);
            ASSERT_TRUE(effect) << effect.error().message;
            constexpr std::array tint{1.0F, 0.0F, 0.0F, 1.0F};
            const auto red = effect->bind(std::as_bytes(std::span{tint}));
            ASSERT_TRUE(red) << red.error().message;
            const fungl::RenderScope scope{*target, {.viewport = pane, .shader = *red}};
            fungl::RenderList layer;
            std::ignore = layer.add(fungl::Rectangle{.size = size});
            ASSERT_NO_FATAL_FAILURE(DrawLayer(*target, layer));
        }

        window->clear();
        ASSERT_NO_FATAL_FAILURE(DrawLayer(*window, sprites));
        const auto first = test::CaptureFrame(*window);
        ASSERT_TRUE(first) << first.error().message;
        ExpectPixel(*first, 0, 0, Blue);
        ExpectPixel(*first, paneX, paneY, Red);
        ExpectPixel(*first, paneX + pane.size.width, paneY + 1, Blue);
        ExpectPixel(*first, size.width - 1, size.height - 1, Green);
        ExpectPixel(*first, size.width, size.height - 1, {});
        SaveOnFailure(*first, "render-texture-first.png");

        target->clear({.r = 1, .g = 1, .b = 1});
        ASSERT_TRUE(target->display());
    }

    window->clear();
    ASSERT_NO_FATAL_FAILURE(DrawLayer(*window, sprites));
    const auto second = test::CaptureFrame(*window);
    ASSERT_TRUE(second) << second.error().message;
    ExpectPixel(*second, paneX, paneY, White);
    ExpectPixel(*second, size.width - 1, size.height - 1, White);
    ExpectPixel(*second, size.width, size.height - 1, {});
    SaveOnFailure(*second, "render-texture-second.png");
}

GPU_TEST(RenderTextureRendering, CompositesTranslucentShapesWithoutApplyingAlphaTwice)
{
    constexpr fungl::Size size{.width = 16, .height = 8};
    constexpr fungl::Size leftHalf{.width = size.width / 2, .height = size.height};
    constexpr float halfAlpha = 0.5F;
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    auto window = fungl::RenderWindow::create();
    ASSERT_TRUE(window) << window.error().message;
    const fungl::Sprite sprite{.texture = target->texture()};

    target->clear({.a = 0});
    target->draw(fungl::Rectangle{.size = leftHalf, .color = {.r = 1, .a = halfAlpha}});
    window->clear({.b = 1});
    window->draw(sprite);
    ASSERT_TRUE(window->display());
    const auto initial = test::CaptureFrame(*window);
    ASSERT_TRUE(initial) << initial.error().message;
    constexpr int leftX = leftHalf.width / 2;
    constexpr int rightX = leftHalf.width + leftX;
    constexpr int centerY = size.height / 2;
    ExpectPixel(*initial, leftX, centerY, {});
    ExpectPixel(*initial, rightX, centerY, {});
    SaveOnFailure(*initial, "render-texture-initial.png");

    ASSERT_TRUE(target->display());
    window->clear({.b = 1});
    window->draw(sprite);
    auto faded = sprite;
    faded.position.x = static_cast<float>(size.width);
    faded.color.a = halfAlpha;
    window->draw(faded);
    ASSERT_TRUE(window->display());
    const auto image = test::CaptureFrame(*window);
    ASSERT_TRUE(image) << image.error().message;
    constexpr int rounding = 2;
    constexpr fungl::Pixel halfRedOverBlue{.r = 128, .b = 127};
    constexpr fungl::Pixel quarterRedOverBlue{.r = 64, .b = 191};
    ExpectPixel(*image, leftX, centerY, halfRedOverBlue, rounding);
    ExpectPixel(*image, rightX, centerY, Blue);
    ExpectPixel(*image, size.width + leftX, centerY, quarterRedOverBlue, rounding);
    SaveOnFailure(*image, "render-texture-alpha.png");
}

GPU_TEST(RenderTextureRendering, ReleasesTheTexturesOfAFrameOnceItIsDisplayed)
{
    constexpr fungl::Size size{.width = 4, .height = 4};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    std::weak_ptr<const void> resource;

    {
        const auto image = fungl::Image::create(size, Red);
        ASSERT_TRUE(image) << image.error().message;
        const auto texture = fungl::Texture::create(*image);
        ASSERT_TRUE(texture) << texture.error().message;
        resource = test::ObserveTexture(*texture);
        target->draw(fungl::Sprite{.texture = *texture});
    }

    EXPECT_FALSE(resource.expired());
    const auto displayed = target->display();
    ASSERT_TRUE(displayed) << displayed.error().message;
    EXPECT_TRUE(resource.expired());
    const auto frame = target->capture();
    ASSERT_TRUE(frame) << frame.error().message;
    EXPECT_TRUE(std::ranges::all_of(frame->pixels(), [](fungl::Pixel pixel) { return pixel == Red; }));
}

GPU_TEST(RenderTextureRendering, ReleasesTheTexturesOfAListWithTheList)
{
    constexpr fungl::Size size{.width = 4, .height = 4};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    std::weak_ptr<const void> resource;

    {
        const auto image = fungl::Image::create(size, Red);
        ASSERT_TRUE(image) << image.error().message;
        const auto texture = fungl::Texture::create(*image);
        ASSERT_TRUE(texture) << texture.error().message;
        resource = test::ObserveTexture(*texture);
        fungl::RenderList list;
        std::ignore = list.add(fungl::Sprite{.texture = *texture});

        // The second frame draws the unchanged list from the same buffer.
        for (int i = 0; i < 2; ++i)
        {
            target->draw(list);
            const auto displayed = target->display();
            ASSERT_TRUE(displayed) << displayed.error().message;
        }
    }

    EXPECT_TRUE(resource.expired());
    const auto frame = target->capture();
    ASSERT_TRUE(frame) << frame.error().message;
    EXPECT_TRUE(std::ranges::all_of(frame->pixels(), [](fungl::Pixel pixel) { return pixel == Red; }));
}
