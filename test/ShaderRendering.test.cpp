#include "Test.h"

import std;
import fungl;
import fungl.scene;
import fungl.vector;

#include "support/Effect.h"
#include "support/WindowTestAccess.h"

namespace
{
    constexpr std::array RedTint{1.0F, 0.0F, 0.0F, 1.0F};
    constexpr std::array GreenTint{0.0F, 1.0F, 0.0F, 1.0F};
    constexpr fungl::Pixel Red{.r = 255};
    constexpr fungl::Pixel Green{.g = 255};
    constexpr fungl::Pixel White{.r = 255, .g = 255, .b = 255};
    constexpr fungl::Size BoxSize{.width = 16, .height = 16};
    constexpr auto BoxWidth = static_cast<float>(BoxSize.width);

    struct Sample
    {
        int x{};
        int y{};
        fungl::Pixel expected;
    };

    auto ExpectPixel(const fungl::Image& image, int x, int y, fungl::Pixel expected) -> void
    {
        const auto pixel = image.getPixel(x, y);
        ASSERT_TRUE(pixel) << pixel.error().message;
        EXPECT_EQ(*pixel, expected) << "At (" << x << ", " << y << ')';
    }

    auto ExpectSamples(const fungl::Image& image, std::span<const Sample> samples) -> void
    {
        for (const auto& [x, y, expected] : samples)
        {
            ExpectPixel(image, x, y, expected);
        }
    }

    auto ExpectBoxCenters(const fungl::Image& image, std::span<const fungl::Pixel> colors) -> void
    {
        for (const auto& [column, color] : std::views::zip(std::views::iota(0), colors))
        {
            ExpectPixel(image, (BoxSize.width * column) + (BoxSize.width / 2), BoxSize.height / 2, color);
        }
    }
}

GPU_TEST(Shader, CapturesParametersMergesEqualNeighborsAndRestoresThePipeline)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    auto nextBox = [x = 0.0F]() mutable
    {
        const fungl::Rectangle box{.position = {.x = x}, .size = BoxSize};
        x += BoxWidth;
        return box;
    };
    window->draw(nextBox());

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
        window->draw(nextBox());
        window->draw(nextBox(), {.shader = *same});
        window->draw(nextBox(), {.shader = *green});
        window->draw(nextBox());
    }

    // Only the queued draws still own the shader and its two parameter values.
    window->draw(nextBox());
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
    ExpectBoxCenters(*image, colors);
}

GPU_TEST(Shader, RestoresTheSameTintAfterSolidAndGradientPathFills)
{
    namespace fv = fungl::vector;
    constexpr fungl::Size size{.width = 4 * BoxSize.width, .height = BoxSize.height};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    const auto shader = test::CreateEffect(*target, true);
    ASSERT_TRUE(shader) << shader.error().message;
    const auto red = shader->bind(std::as_bytes(std::span{RedTint}));
    ASSERT_TRUE(red) << red.error().message;

    constexpr fungl::Point right{.x = BoxWidth};
    constexpr fungl::Point down{.y = static_cast<float>(BoxSize.height)};
    fv::Path triangle;
    triangle.moveTo({}).lineTo(right).lineTo(down).close();
    fv::Path square;
    square.moveTo({}).lineTo(right).lineTo(right + down).lineTo(down).close();
    constexpr fv::GradientStop blue{.offset = 0.25F, .color = {.b = 1}};
    constexpr fv::GradientStop white{.offset = 0.75F, .color = {.r = 1, .g = 1, .b = 1}};
    const auto solid = fv::Fill::create(triangle, {.color = {.g = 1}});
    const auto gradient = fv::Fill::create(square, {.gradient = fv::Gradient::linear({}, right, {blue, white})});
    ASSERT_TRUE(solid) << solid.error().message;
    ASSERT_TRUE(gradient) << gradient.error().message;
    fungl::RenderList paths;
    ASSERT_TRUE(paths.setTransform(paths.add(*solid), {.tx = BoxWidth}));
    ASSERT_TRUE(paths.setTransform(paths.add(*gradient), {.tx = 2 * BoxWidth}));

    // Both rectangles use the same binding. The intervening paths can use
    // the same fragment uniform slot for their own data.
    constexpr fungl::Rectangle last{.position = {.x = 3 * BoxWidth}, .size = BoxSize};
    target->clear();
    target->draw(fungl::Rectangle{.size = BoxSize}, {.shader = *red});
    target->draw(paths);
    target->draw(last, {.shader = *red});
    const auto displayed = target->display();
    ASSERT_TRUE(displayed) << displayed.error().message;
    const auto image = target->capture();
    ASSERT_TRUE(image) << image.error().message;

    constexpr std::array samples{
        Sample{.x = 8, .y = 8, .expected = Red},
        // Opposite sides of the triangle's diagonal.
        Sample{.x = 18, .y = 8, .expected = Green},
        Sample{.x = 29, .y = 8, .expected = {}},
        // Both ends of the gradient clamp to exact colors.
        Sample{.x = 34, .y = 8, .expected = {.b = 255}},
        Sample{.x = 45, .y = 8, .expected = White},
        Sample{.x = 56, .y = 8, .expected = Red},
    };
    ExpectSamples(*image, samples);
}

GPU_TEST(Shader, KeepsDrawingAfterThePresentModeChanges)
{
    using fungl::PresentMode;
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    const auto shader = test::CreateEffect(*window, true);
    ASSERT_TRUE(shader) << shader.error().message;
    const auto red = shader->bind(std::as_bytes(std::span{RedTint}));
    ASSERT_TRUE(red);

    for (const auto mode : {PresentMode::Immediate, PresentMode::Mailbox, PresentMode::VSync})
    {
        SCOPED_TRACE(std::to_underlying(mode));

        if (!window->supportsPresentMode(mode))
        {
            continue;
        }

        const auto changed = window->setPresentMode(mode);
        ASSERT_TRUE(changed) << changed.error().message;
        EXPECT_TRUE(test::KeepsSwapchainFormat(*window));
        window->clear({});
        window->draw(fungl::Rectangle{.size = BoxSize}, {.shader = *red});
        const auto shown = window->display();
        ASSERT_TRUE(shown) << shown.error().message;
        const auto image = test::CaptureFrame(*window);
        ASSERT_TRUE(image) << image.error().message;
        constexpr std::array colors{Red};
        ExpectBoxCenters(*image, colors);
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
    constexpr fungl::Viewport pane{.position = {.x = 16, .y = 8}, .size = {.width = 32, .height = 16}};
    constexpr fungl::Camera camera{.position = fungl::Point{}};
    window->clear({});

    // Each box extends past one edge of the pane. The first scope exits
    // before the second pushes an independently bound copy of the same tint.
    constexpr fungl::Rectangle leftBox{.position = {.x = -24, .y = -8}, .size = {.width = 20, .height = 16}};
    constexpr fungl::Rectangle rightBox{.position = {.x = 4, .y = -8}, .size = leftBox.size};
    const auto draw = [&](const fungl::Rectangle& box, const fungl::ShaderBinding& tint)
    {
        const fungl::RenderScope scope{*window, {.viewport = pane, .camera = camera, .shader = tint}};
        window->draw(box);
    };
    draw(leftBox, *left);
    draw(rightBox, *right);
    ASSERT_TRUE(window->display());
    const auto stats = test::LastRenderStats(*window);
    EXPECT_EQ(stats.passes, 1UZ);
    EXPECT_EQ(stats.draws, 1UZ);
    EXPECT_EQ(stats.pipelineBinds, 1UZ);
    EXPECT_EQ(stats.vertexPushes, 1UZ);
    EXPECT_EQ(stats.fragmentPushes, 1UZ);
    const auto image = test::CaptureFrame(*window);
    ASSERT_TRUE(image) << image.error().message;
    constexpr std::array samples{
        Sample{.x = 15, .y = 16, .expected = {}},
        Sample{.x = 16, .y = 16, .expected = Red},
        // The gap between the two boxes must remain clear.
        Sample{.x = 32, .y = 16, .expected = {}},
        Sample{.x = 47, .y = 16, .expected = Red},
        Sample{.x = 48, .y = 16, .expected = {}},
    };
    ExpectSamples(*image, samples);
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
    std::ignore = list.add(fungl::Rectangle{.size = BoxSize});
    window->draw(list, {.shader = *red});
    window->draw(list, {.transform = {.tx = BoxWidth}, .shader = *red});
    window->draw(list, {.transform = {.tx = 2 * BoxWidth}, .shader = *green});
    ASSERT_TRUE(window->display());
    const auto stats = test::LastRenderStats(*window);
    EXPECT_EQ(stats.passes, 1UZ);
    EXPECT_EQ(stats.draws, 3UZ);
    EXPECT_EQ(stats.pipelineBinds, 1UZ);
    EXPECT_EQ(stats.vertexPushes, 3UZ);
    EXPECT_EQ(stats.fragmentPushes, 2UZ);
    const auto image = test::CaptureFrame(*window);
    ASSERT_TRUE(image) << image.error().message;
    constexpr std::array colors{Red, Red, Green};
    ExpectBoxCenters(*image, colors);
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
    const auto source = fungl::Image::create({.width = 1, .height = 1}, texel);
    ASSERT_TRUE(source) << source.error().message;
    const auto texture = fungl::Texture::create(*source);
    ASSERT_TRUE(texture) << texture.error().message;
    const auto sprite = [&](float x) { return fungl::Sprite{.texture = *texture, .position = {.x = x}, .size = BoxSize}; };
    fungl::scene::Scene scene;
    const auto root = scene.root();
    constexpr fungl::Size marker{.width = 8, .height = 8};
    ASSERT_TRUE(scene.add(root, fungl::Rectangle{.size = marker}));
    const auto group = scene.addGroup(root);
    ASSERT_TRUE(group);
    ASSERT_TRUE(scene.setShader(*group, *green));
    const auto pane = scene.addGroup(*group);
    ASSERT_TRUE(pane);
    constexpr fungl::Viewport viewport{.position = {.x = 8, .y = 16}, .size = {.width = 56, .height = 32}};
    ASSERT_TRUE(scene.setViewport(*pane, viewport));
    ASSERT_TRUE(scene.add(*pane, sprite(0)));
    const auto reset = scene.add(*pane, sprite(BoxWidth));
    const auto overrideLeaf = scene.add(*pane, sprite(2 * BoxWidth));
    ASSERT_TRUE(reset && overrideLeaf);
    ASSERT_TRUE(scene.setShader(*reset, fungl::ShaderBinding{}));
    ASSERT_TRUE(scene.setShader(*overrideLeaf, *red));
    ASSERT_TRUE(scene.add(*pane, sprite(3 * BoxWidth)));
    fungl::Text label;
    label.text = "A";
    label.position = {.y = static_cast<float>(BoxSize.height)};
    label.scale = 2;
    ASSERT_TRUE(scene.add(*pane, label));
    ASSERT_TRUE(scene.add(root, fungl::Rectangle{.position = {.x = 88}, .size = marker}));
    constexpr fungl::Viewport outerPane{.position = {.x = 8, .y = 8}, .size = {.width = 120, .height = 64}};
    const fungl::RenderState outer{.viewport = outerPane, .shader = *red};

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
    constexpr std::array firstSamples{
        Sample{.x = 12, .y = 12, .expected = Red},
        Sample{.x = 24, .y = 32, .expected = Green},
        Sample{.x = 40, .y = 32, .expected = texel},
        Sample{.x = 56, .y = 32, .expected = Red},
        Sample{.x = 71, .y = 32, .expected = Green},
        Sample{.x = 72, .y = 32, .expected = {}},
        // The top left of the bitmap A is transparent, then the stroke starts.
        Sample{.x = 16, .y = 40, .expected = {}},
        Sample{.x = 18, .y = 40, .expected = Green},
        Sample{.x = 100, .y = 12, .expected = Red},
    };
    ExpectSamples(*first, firstSamples);

    window->draw(scene.renderList(), outer);
    scene.clear();
    ASSERT_TRUE(window->display());
    const auto stats = test::LastRenderStats(*window);
    EXPECT_EQ(stats.uploads, 0UZ);
    EXPECT_EQ(stats.draws, 4UZ); // Fill, one sprite run, text, fill.
    const fungl::RenderScope empty{*window, {.viewport = fungl::Viewport{}}};
    const auto replay = test::CaptureFrame(*window);
    ASSERT_TRUE(replay) << replay.error().message;
    constexpr std::array replaySamples{
        Sample{.x = 40, .y = 32, .expected = Green},
        Sample{.x = 56, .y = 32, .expected = Green},
        Sample{.x = 18, .y = 40, .expected = Green},
        Sample{.x = 100, .y = 12, .expected = Red},
    };
    ExpectSamples(*replay, replaySamples);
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

    const auto image = fungl::Image::create({.width = 1, .height = 1}, White);
    ASSERT_TRUE(image) << image.error().message;
    const auto texture = fungl::Texture::create(*image);
    ASSERT_TRUE(texture) << texture.error().message;
    const fungl::Sprite icon{.texture = *texture, .size = BoxSize};
    label.scale = 0;

    // A single captured drawable can fail partway through. Only the prefix
    // before that failure may contribute a shader compatibility error.
    struct Mixed
    {
        fungl::Sprite sprite;
        fungl::Text text;
        bool spriteFirst{};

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
        std::ignore = list.add(Mixed{.sprite = icon, .text = label, .spriteFirst = spriteFirst});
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
    ExpectPixel(*recovered, BoxSize.width / 2, BoxSize.height / 2, White);
}
