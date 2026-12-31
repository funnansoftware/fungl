#include "Test.h"

import std;
import fungl;
import fungl.scene;

#include "support/Effect.h"

GPU_TEST(Shader, LimitsParameterBlocksToThePortableUniformRange)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;

    // SDL's Vulkan backend binds only 4 KiB of each pushed uniform block.
    constexpr auto limit = 4UZ * 1024;
    const auto largest = test::CreateEffect(*window, true, limit);
    EXPECT_TRUE(largest) << largest.error().message;
    const auto oversized = test::CreateEffect(*window, true, limit + 16);
    ASSERT_FALSE(oversized);
    EXPECT_EQ(oversized.error().code, fungl::ErrorCode::ShaderCreationFailed);
}

GPU_TEST(Shader, CustomFillAcceptsHardMeshesAndRejectsAnalyticCoverage)
{
    constexpr fungl::Size size{.width = 8, .height = 2};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    const auto shader = test::CreateEffect(*target, true);
    ASSERT_TRUE(shader) << shader.error().message;
    constexpr std::array green{0.0F, 1.0F, 0.0F, 1.0F};
    const auto binding = shader->bind(std::as_bytes(std::span{green}));
    ASSERT_TRUE(binding) << binding.error().message;

    const auto check = [&](const auto& source)
    {
        target->draw(source, {.shader = *binding, .edges = fungl::EdgeMode::Smooth});
        const auto rejected = target->display();
        ASSERT_FALSE(rejected);
        EXPECT_EQ(rejected.error().code, fungl::ErrorCode::IncompatibleShader);

        target->draw(source, {.shader = *binding, .edges = fungl::EdgeMode::Hard});
        const auto displayed = target->display();
        ASSERT_TRUE(displayed) << displayed.error().message;
        const auto frame = target->capture();
        ASSERT_TRUE(frame) << frame.error().message;
        EXPECT_TRUE(std::ranges::all_of(frame->pixels(), [](fungl::Pixel pixel) { return pixel == fungl::Pixel{.g = 255}; }));
    };

    constexpr fungl::Line line{.start = {.y = 1}, .end = {.x = 8, .y = 1}, .thickness = 2};
    fungl::RenderList retained;
    std::ignore = retained.add(line);
    check(line);
    check(retained);

    constexpr fungl::Circle circle{.radius = 16};
    retained.clear();
    std::ignore = retained.add(circle);
    check(circle);
    check(retained);

    constexpr fungl::Arc arc{.radius = 4, .sweepAngle = 90};
    target->draw(arc, {.shader = *binding});
    const auto rejected = target->display();
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, fungl::ErrorCode::IncompatibleShader);
}

GPU_TEST(Shader, CircularViewportClipsCustomFragmentsOnceAndRestoresTheScissor)
{
    constexpr fungl::Size size{.width = 16, .height = 12};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    const auto shader = test::CreateEffect(*target, true);
    ASSERT_TRUE(shader) << shader.error().message;
    constexpr std::array green{0.0F, 1.0F, 0.0F, 0.5F};
    const auto binding = shader->bind(std::as_bytes(std::span{green}));
    ASSERT_TRUE(binding) << binding.error().message;
    constexpr fungl::Viewport pane{.size = size, .mask = fungl::CircleMask{.center = {.x = 7.5F, .y = 5.5F}, .radius = 5}};
    target->draw(fungl::Rectangle{.size = size}, {.viewport = pane, .shader = *binding});
    target->draw(fungl::Rectangle{.size = {.width = 1, .height = 1}, .color = {.r = 1}});
    ASSERT_TRUE(target->display());
    const auto frame = target->capture();
    ASSERT_TRUE(frame) << frame.error().message;

    for (int y = 0; y < size.height; ++y)
    {
        for (int x = 0; x < size.width; ++x)
        {
            const auto pixel = frame->getPixel(x, y);
            ASSERT_TRUE(pixel);
            const bool inside = ((x - 7) * (x - 7)) + ((y - 5) * (y - 5)) <= 25;
            EXPECT_EQ(pixel->r, x == 0 && y == 0 ? 255 : 0);
            EXPECT_NEAR(pixel->g, inside ? 128 : 0, 1);
        }
    }
}

GPU_TEST(Shader, SceneBindingSurvivesClosingTheWindowThatCreatedIt)
{
    fungl::scene::Scene scene;
    const auto root = scene.root();

    {
        auto original = fungl::Window::create();
        ASSERT_TRUE(original) << original.error().message;
        const auto shader = test::CreateEffect(*original);
        ASSERT_TRUE(shader) << shader.error().message;
        constexpr std::array tint{0.5F, 1.0F, 0.25F, 1.0F};
        const auto binding = shader->bind(std::as_bytes(std::span{tint}));
        ASSERT_TRUE(binding) << binding.error().message;
        ASSERT_TRUE(scene.setShader(root, *binding));
        original->close();
    }

    // The scene alone keeps the shader alive between windows. Create the
    // texture afterwards so it cannot accidentally keep the device alive.
    auto replacement = fungl::Window::create();
    ASSERT_TRUE(replacement) << replacement.error().message;
    const auto image = fungl::Image::create({.width = 1, .height = 1}, fungl::Pixel{.r = 255, .g = 255, .b = 255});
    ASSERT_TRUE(image) << image.error().message;
    const auto texture = fungl::Texture::create(*image);
    ASSERT_TRUE(texture) << texture.error().message;
    ASSERT_TRUE(scene.add(root, fungl::Rectangle{.size = {32, 32}}));
    ASSERT_TRUE(scene.add(root, fungl::Sprite{.texture = *texture, .position = {16, 16}, .size = {32, 32}}));
    replacement->draw(scene);
    scene.clear();
    const auto presented = replacement->display();
    ASSERT_TRUE(presented) << presented.error().message;
}

GPU_TEST(Shader, SpriteShadersReadTheExactSizeOfAnImage)
{
    auto probe = fungl::RenderTexture::create({.width = 1, .height = 1});
    ASSERT_TRUE(probe) << probe.error().message;
    const auto mirror = test::CreateMirror(*probe);
    ASSERT_TRUE(mirror) << mirror.error().message;
    constexpr std::array white{1.0F, 1.0F, 1.0F, 1.0F};
    const auto binding = mirror->bind(std::as_bytes(std::span{white}));
    ASSERT_TRUE(binding) << binding.error().message;

    // Transfer rows hold a multiple of 64 texels.
    for (const int width : {1, 5, 63, 64, 65, 193})
    {
        SCOPED_TRACE(std::format("width {}", width));
        const fungl::Size size{.width = width, .height = 3};
        auto image = fungl::Image::create(size);
        ASSERT_TRUE(image) << image.error().message;

        for (auto&& [pixel, i] : std::views::zip(image->pixels(), std::views::iota(0)))
        {
            pixel = {.r = static_cast<std::uint8_t>(i % width), .g = static_cast<std::uint8_t>(i / width)};
        }

        const auto texture = fungl::Texture::create(*image);
        ASSERT_TRUE(texture) << texture.error().message;
        auto target = fungl::RenderTexture::create(size);
        ASSERT_TRUE(target) << target.error().message;

        // The shader reverses the columns and the flip reverses the rows.
        target->draw(fungl::Sprite{.texture = *texture, .flipY = true}, {.shader = *binding});
        const auto displayed = target->display();
        ASSERT_TRUE(displayed) << displayed.error().message;
        const auto frame = target->capture();
        ASSERT_TRUE(frame) << frame.error().message;
        EXPECT_TRUE(std::ranges::equal(frame->pixels(), image->pixels() | std::views::reverse));
    }
}
