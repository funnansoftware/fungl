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
    auto window = fungl::RenderWindow::create();
    ASSERT_TRUE(window) << window.error().message;
    fungl::RenderList sprites;

    {
        constexpr fungl::Size size{.width = 17, .height = 11};
        auto target = fungl::RenderTexture::create(size);
        ASSERT_TRUE(target) << target.error().message;
        std::ignore = sprites.add(fungl::Sprite{.texture = target->texture()});

        auto tile = fungl::RenderTexture::create({.width = 6, .height = 4});
        ASSERT_TRUE(tile) << tile.error().message;
        tile->clear({.g = 1});
        ASSERT_TRUE(tile->display());
        target->clear({.b = 1});
        target->draw(fungl::Sprite{.texture = tile->texture(), .position = {.x = 11, .y = 7}});

        {
            constexpr fungl::Viewport pane{.position = {.x = 2, .y = 1}, .size = {.width = 5, .height = 3}};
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
        ExpectPixel(*first, 2, 1, Red);
        ExpectPixel(*first, 7, 2, Blue);
        ExpectPixel(*first, 16, 10, Green);
        ExpectPixel(*first, 17, 10, {});
        SaveOnFailure(*first, "render-texture-first.png");

        target->clear({.r = 1, .g = 1, .b = 1});
        ASSERT_TRUE(target->display());
    }

    window->clear();
    ASSERT_NO_FATAL_FAILURE(DrawLayer(*window, sprites));
    const auto second = test::CaptureFrame(*window);
    ASSERT_TRUE(second) << second.error().message;
    ExpectPixel(*second, 2, 1, White);
    ExpectPixel(*second, 16, 10, White);
    ExpectPixel(*second, 17, 10, {});
    SaveOnFailure(*second, "render-texture-second.png");
}

GPU_TEST(RenderTextureRendering, CompositesTranslucentShapesWithoutApplyingAlphaTwice)
{
    auto target = fungl::RenderTexture::create({.width = 16, .height = 8});
    ASSERT_TRUE(target) << target.error().message;
    auto window = fungl::RenderWindow::create();
    ASSERT_TRUE(window) << window.error().message;
    const fungl::Sprite sprite{.texture = target->texture()};

    target->clear({.a = 0});
    target->draw(fungl::Rectangle{.size = {.width = 8, .height = 8}, .color = {.r = 1, .a = 0.5F}});
    window->clear({.b = 1});
    window->draw(sprite);
    ASSERT_TRUE(window->display());
    const auto initial = test::CaptureFrame(*window);
    ASSERT_TRUE(initial) << initial.error().message;
    ExpectPixel(*initial, 4, 4, {});
    ExpectPixel(*initial, 12, 4, {});
    SaveOnFailure(*initial, "render-texture-initial.png");

    ASSERT_TRUE(target->display());
    window->clear({.b = 1});
    window->draw(sprite);
    auto faded = sprite;
    faded.position.x = 16;
    faded.color.a = 0.5F;
    window->draw(faded);
    ASSERT_TRUE(window->display());
    const auto image = test::CaptureFrame(*window);
    ASSERT_TRUE(image) << image.error().message;
    constexpr int rounding = 2;
    ExpectPixel(*image, 4, 4, {.r = 128, .b = 127}, rounding);
    ExpectPixel(*image, 12, 4, Blue);
    ExpectPixel(*image, 20, 4, {.r = 64, .b = 191}, rounding);
    SaveOnFailure(*image, "render-texture-alpha.png");
}
