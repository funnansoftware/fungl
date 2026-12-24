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
