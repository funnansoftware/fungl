#include "Test.h"

import std;
import fungl;
import fungl.scene;

#include "support/Effect.h"
#include "support/WindowTestAccess.h"

namespace
{
    constexpr std::array RedTint{1.0F, 0.0F, 0.0F, 1.0F};
    constexpr std::array GreenTint{0.0F, 1.0F, 0.0F, 1.0F};
    constexpr fungl::Pixel Red{.r = 255};
    constexpr fungl::Pixel Green{.g = 255};
    constexpr fungl::Pixel White{.r = 255, .g = 255, .b = 255};

    auto ExpectPixel(const fungl::Image& image, int x, int y, fungl::Pixel expected) -> void
    {
        const auto pixel = image.getPixel(x, y);
        ASSERT_TRUE(pixel) << pixel.error().message;
        EXPECT_EQ(*pixel, expected) << "At (" << x << ", " << y << ')';
    }
}

GPU_TEST(Shader, CapturesParametersMergesEqualNeighborsAndRestoresThePipeline)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    const auto box = [](float x) { return fungl::Rectangle{.position = {x, 0}, .size = {16, 16}}; };
    window->draw(box(0));

    {
        const auto shader = test::CreateEffect(*window, true);
        ASSERT_TRUE(shader) << shader.error().message;
        auto parameters = RedTint;
        const auto red = shader->bind(std::as_bytes(std::span{parameters}));
        const auto same = shader->bind(std::as_bytes(std::span{parameters}));
        parameters = GreenTint;
        const auto green = shader->bind(std::as_bytes(std::span{parameters}));
        ASSERT_TRUE(red && same && green);
        const fungl::RenderScope scope{*window, {.shader = *red}};
        window->draw(box(16));
        window->draw(box(32), {.shader = *same});
        window->draw(box(48), {.shader = *green});
        window->draw(box(64));
    }

    // Only the queued draws still own the shader and its two parameter values.
    window->draw(box(80));
    ASSERT_TRUE(window->display());
    const auto stats = test::LastRenderStats(*window);
    EXPECT_EQ(stats.passes, 1UZ);
    EXPECT_EQ(stats.draws, 5UZ);
    EXPECT_EQ(stats.pipelineBinds, 3UZ);
    EXPECT_EQ(stats.vertexPushes, 1UZ);
    EXPECT_EQ(stats.fragmentPushes, 3UZ);
    const auto image = test::CaptureFrame(*window);
    ASSERT_TRUE(image) << image.error().message;
    constexpr std::array colors{White, Red, Red, Green, Red, White};

    for (const auto& [x, color] : std::views::zip(std::views::iota(0), colors))
    {
        ExpectPixel(*image, (16 * x) + 8, 8, color);
    }
}

GPU_TEST(Shader, AdjacentEquivalentRenderScopesShareOneClippedDraw)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    const auto shader = test::CreateEffect(*window, true);
    ASSERT_TRUE(shader) << shader.error().message;
    const auto left = shader->bind(std::as_bytes(std::span{RedTint}));
    const auto right = shader->bind(std::as_bytes(std::span{RedTint}));
    ASSERT_TRUE(left && right);
    constexpr fungl::Viewport pane{.position = {16, 8}, .size = {32, 16}};
    constexpr fungl::Camera camera{.position = fungl::Point{}};
    window->clear({});

    // Each box extends past one edge of the pane. The first scope exits
    // before the second pushes an independently bound copy of the same tint.
    const auto draw = [&](float x, const fungl::ShaderBinding& tint)
    {
        const fungl::RenderScope scope{*window, {.viewport = pane, .camera = camera, .shader = tint}};
        window->draw(fungl::Rectangle{.position = {x, -8}, .size = {20, 16}});
    };
    draw(-24, *left);
    draw(4, *right);
    ASSERT_TRUE(window->display());
    const auto stats = test::LastRenderStats(*window);
    EXPECT_EQ(stats.passes, 1UZ);
    EXPECT_EQ(stats.draws, 1UZ);
    EXPECT_EQ(stats.pipelineBinds, 1UZ);
    EXPECT_EQ(stats.vertexPushes, 1UZ);
    EXPECT_EQ(stats.fragmentPushes, 1UZ);
    const auto image = test::CaptureFrame(*window);
    ASSERT_TRUE(image) << image.error().message;
    ExpectPixel(*image, 15, 16, {});
    ExpectPixel(*image, 16, 16, Red);
    ExpectPixel(*image, 32, 16, {});
    ExpectPixel(*image, 47, 16, Red);
    ExpectPixel(*image, 48, 16, {});
}

GPU_TEST(Shader, ReusesPipelineAndParametersAcrossRetainedLayers)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    const auto shader = test::CreateEffect(*window, true);
    ASSERT_TRUE(shader) << shader.error().message;
    const auto red = shader->bind(std::as_bytes(std::span{RedTint}));
    const auto green = shader->bind(std::as_bytes(std::span{GreenTint}));
    ASSERT_TRUE(red && green);
    fungl::RenderList list;
    std::ignore = list.add(fungl::Rectangle{.size = {16, 16}});
    window->draw(list, {.shader = *red});
    window->draw(list, {.transform = {.tx = 16}, .shader = *red});
    window->draw(list, {.transform = {.tx = 32}, .shader = *green});
    ASSERT_TRUE(window->display());
    const auto stats = test::LastRenderStats(*window);
    EXPECT_EQ(stats.passes, 1UZ);
    EXPECT_EQ(stats.draws, 3UZ);
    EXPECT_EQ(stats.pipelineBinds, 1UZ);
    EXPECT_EQ(stats.vertexPushes, 3UZ);
    EXPECT_EQ(stats.fragmentPushes, 2UZ);
    const auto image = test::CaptureFrame(*window);
    ASSERT_TRUE(image) << image.error().message;
    ExpectPixel(*image, 8, 8, Red);
    ExpectPixel(*image, 24, 8, Red);
    ExpectPixel(*image, 40, 8, Green);
}

GPU_TEST(Shader, SceneOverridesSplitOneTextureAndRestoreAcrossViewportsAndMasks)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    const auto shader = test::CreateEffect(*window);
    ASSERT_TRUE(shader) << shader.error().message;
    const auto red = shader->bind(std::as_bytes(std::span{RedTint}));
    const auto green = shader->bind(std::as_bytes(std::span{GreenTint}));
    ASSERT_TRUE(red && green);
    constexpr fungl::Pixel texel{.r = 255, .g = 255, .b = 64};
    const auto source = fungl::Image::create({1, 1}, texel);
    ASSERT_TRUE(source) << source.error().message;
    const auto texture = fungl::Texture::create(*source);
    ASSERT_TRUE(texture) << texture.error().message;
    const auto sprite = [&](float x) { return fungl::Sprite{.texture = *texture, .position = {x, 0}, .size = {16, 16}}; };
    fungl::scene::Scene scene;
    const auto root = scene.root();
    ASSERT_TRUE(scene.add(root, fungl::Rectangle{.size = {8, 8}}));
    const auto group = scene.addGroup(root);
    ASSERT_TRUE(group);
    ASSERT_TRUE(scene.setShader(*group, *green));
    const auto pane = scene.addGroup(*group);
    ASSERT_TRUE(pane);
    ASSERT_TRUE(scene.setViewport(*pane, fungl::Viewport{.position = {8, 16}, .size = {56, 32}}));
    ASSERT_TRUE(scene.add(*pane, sprite(0)));
    const auto reset = scene.add(*pane, sprite(16));
    const auto overrideLeaf = scene.add(*pane, sprite(32));
    ASSERT_TRUE(reset && overrideLeaf);
    ASSERT_TRUE(scene.setShader(*reset, fungl::ShaderBinding{}));
    ASSERT_TRUE(scene.setShader(*overrideLeaf, *red));
    ASSERT_TRUE(scene.add(*pane, sprite(48)));
    fungl::Text label;
    label.text = "A";
    label.position = {0, 16};
    label.scale = 2;
    ASSERT_TRUE(scene.add(*pane, label));
    ASSERT_TRUE(scene.add(root, fungl::Rectangle{.position = {88, 0}, .size = {8, 8}}));
    const fungl::RenderState outer{.viewport = fungl::Viewport{.position = {8, 8}, .size = {120, 64}}, .shader = *red};

    {
        const fungl::RenderScope scope{*window, outer};
        window->draw(scene);
    }

    // Release the two overrides before display. This submission still needs
    // the original four sprite runs, including the switch back from built-in.
    ASSERT_TRUE(scene.setShader(*reset, std::nullopt));
    ASSERT_TRUE(scene.setShader(*overrideLeaf, std::nullopt));
    ASSERT_TRUE(window->display());
    const auto initial = test::LastRenderStats(*window);
    EXPECT_GT(initial.uploads, 0UZ);
    EXPECT_EQ(initial.draws, 7UZ); // Fill, four sprite runs, text, fill.
    const auto first = test::CaptureFrame(*window);
    ASSERT_TRUE(first) << first.error().message;
    ExpectPixel(*first, 12, 12, Red);
    ExpectPixel(*first, 24, 32, Green);
    ExpectPixel(*first, 40, 32, texel);
    ExpectPixel(*first, 56, 32, Red);
    ExpectPixel(*first, 71, 32, Green);
    ExpectPixel(*first, 72, 32, {});
    // The top left of the bitmap A is transparent, then the stroke starts.
    ExpectPixel(*first, 16, 40, {});
    ExpectPixel(*first, 18, 40, Green);
    ExpectPixel(*first, 100, 12, Red);

    window->draw(scene.renderList(), outer);
    scene.clear();
    ASSERT_TRUE(window->display());
    const auto stats = test::LastRenderStats(*window);
    EXPECT_EQ(stats.uploads, 0UZ);
    EXPECT_EQ(stats.draws, 4UZ); // Fill, one sprite run, text, fill.
    const fungl::RenderScope empty{*window, {.viewport = fungl::Viewport{}}};
    const auto replay = test::CaptureFrame(*window);
    ASSERT_TRUE(replay) << replay.error().message;
    ExpectPixel(*replay, 40, 32, Green);
    ExpectPixel(*replay, 56, 32, Green);
    ExpectPixel(*replay, 18, 40, Green);
    ExpectPixel(*replay, 100, 12, Red);
}

GPU_TEST(Shader, ReportsInvalidInputsAndTheFirstIncompatibleDrawInPainterOrder)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    const auto missing = fungl::Shader::create(*window, {});
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, fungl::ErrorCode::ShaderCreationFailed);
    const auto misaligned = test::CreateEffect(*window, true, 12);
    ASSERT_FALSE(misaligned);
    EXPECT_EQ(misaligned.error().code, fungl::ErrorCode::ShaderCreationFailed);
    const auto shader = test::CreateEffect(*window, true);
    ASSERT_TRUE(shader) << shader.error().message;
    const auto invalid = shader->bind();
    ASSERT_FALSE(invalid);
    EXPECT_EQ(invalid.error().code, fungl::ErrorCode::InvalidShaderParameters);
    const auto binding = shader->bind(std::as_bytes(std::span{RedTint}));
    ASSERT_TRUE(binding);
    EXPECT_TRUE(binding->supports(fungl::ShaderInput::Fill));
    EXPECT_FALSE(binding->supports(fungl::ShaderInput::Text));
    EXPECT_FALSE(binding->supports(fungl::ShaderInput::Sprite));
    fungl::Text label;
    label.text = "A";
    window->draw(label, {.shader = *binding});
    const auto rejected = window->display();
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, fungl::ErrorCode::IncompatibleShader);

    const auto image = fungl::Image::create({1, 1}, White);
    ASSERT_TRUE(image) << image.error().message;
    const auto texture = fungl::Texture::create(*image);
    ASSERT_TRUE(texture) << texture.error().message;
    const fungl::Sprite icon{.texture = *texture, .size = {16, 16}};
    label.scale = 0;

    // A single captured drawable can fail partway through. Only the prefix
    // before that failure may contribute a shader compatibility error.
    struct Mixed
    {
        const fungl::Sprite& sprite;
        const fungl::Text& text;
        bool spriteFirst;

        auto draw(fungl::DrawList& list) const -> void
        {
            if (spriteFirst)
            {
                list.draw(sprite);
                list.draw(text);
            }
            else
            {
                list.draw(text);
                list.draw(sprite);
            }
        }
    };

    for (const bool spriteFirst : {false, true})
    {
        fungl::RenderList list;
        std::ignore = list.add(Mixed{icon, label, spriteFirst});
        window->draw(list, {.shader = *binding});
        const auto result = window->display();
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, spriteFirst ? fungl::ErrorCode::IncompatibleShader : fungl::ErrorCode::TextRenderingFailed);
    }

    fungl::scene::Scene scene;
    const auto root = scene.root();
    ASSERT_TRUE(scene.setShader(root, *binding));
    const auto broken = scene.add(root, label);
    const auto sprite = scene.add(root, icon);
    ASSERT_TRUE(broken && sprite);
    const auto check = [&](fungl::ErrorCode expected)
    {
        window->draw(scene);
        const auto result = window->display();
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, expected);
    };

    // The failed label contributes zero triangles, so both entries start at zero.
    ASSERT_NO_FATAL_FAILURE(check(fungl::ErrorCode::TextRenderingFailed));
    ASSERT_TRUE(scene.moveBefore(*sprite, *broken));
    ASSERT_NO_FATAL_FAILURE(check(fungl::ErrorCode::IncompatibleShader));
    ASSERT_TRUE(scene.setShader(*sprite, fungl::ShaderBinding{}));
    ASSERT_NO_FATAL_FAILURE(check(fungl::ErrorCode::TextRenderingFailed));
    ASSERT_TRUE(scene.remove(*broken));
    window->draw(scene);
    ASSERT_TRUE(window->display());
    const auto recovered = test::CaptureFrame(*window);
    ASSERT_TRUE(recovered) << recovered.error().message;
    ExpectPixel(*recovered, 8, 8, White);
}
