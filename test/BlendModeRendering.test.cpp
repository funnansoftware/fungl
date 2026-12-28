#include "Test.h"

import std;
import fungl;
import fungl.scene;

#include "support/Effect.h"
#include "support/WindowTestAccess.h"

namespace
{
    // Both modes give clearly different results for this pair. The translucent
    // clear also shows whether a draw changed the destination alpha.
    constexpr fungl::Color Background{.r = 0.2F, .g = 0.4F, .b = 0.6F, .a = 0.5F};
    constexpr fungl::Color Source{.r = 1.0F, .g = 0.6F, .b = 0.2F, .a = 0.5F};
    constexpr fungl::Pixel SourceTexel{.r = 255, .g = 153, .b = 51, .a = 128};
    constexpr fungl::Size BoxSize{.width = 16, .height = 16};
    constexpr float Row = 8;

    [[nodiscard]] auto Alpha(fungl::Color source, fungl::Color destination = Background) -> fungl::Color
    {
        const auto keep = 1.0F - source.a;
        return {.r = (source.r * source.a) + (destination.r * keep),
                .g = (source.g * source.a) + (destination.g * keep),
                .b = (source.b * source.a) + (destination.b * keep),
                .a = source.a + (destination.a * keep)};
    }

    [[nodiscard]] auto Additive(fungl::Color source, fungl::Color destination = Background) -> fungl::Color
    {
        return {.r = std::min(1.0F, destination.r + (source.r * source.a)),
                .g = std::min(1.0F, destination.g + (source.g * source.a)),
                .b = std::min(1.0F, destination.b + (source.b * source.a)),
                .a = destination.a};
    }

    [[nodiscard]] auto Channel(float value) -> std::uint8_t
    {
        constexpr auto maximum = 255.0F;
        return static_cast<std::uint8_t>(std::lround(value * maximum));
    }

    [[nodiscard]] auto ToPixel(fungl::Color color) -> fungl::Pixel
    {
        return {.r = Channel(color.r), .g = Channel(color.g), .b = Channel(color.b), .a = Channel(color.a)};
    }

    [[nodiscard]] auto ColumnX(int column) -> float
    {
        constexpr float left = 8;
        constexpr float spacing = 24;
        return left + (spacing * static_cast<float>(column));
    }

    [[nodiscard]] auto Box(int column, fungl::Color color = Source) -> fungl::Rectangle
    {
        return {.position = {.x = ColumnX(column), .y = Row}, .size = BoxSize, .color = color};
    }

    [[nodiscard]] auto Near(fungl::Pixel actual, fungl::Pixel expected) -> bool
    {
        // Software and hardware rasterizers can round a blend differently.
        constexpr auto tolerance = 2;
        const auto close = [](std::uint8_t left, std::uint8_t right)
        { return std::abs(static_cast<int>(left) - static_cast<int>(right)) <= tolerance; };
        return close(actual.r, expected.r) && close(actual.g, expected.g) && close(actual.b, expected.b) && close(actual.a, expected.a);
    }

    [[nodiscard]] auto Describe(fungl::Pixel pixel) -> std::string
    {
        return std::format("({}, {}, {}, {})", pixel.r, pixel.g, pixel.b, pixel.a);
    }

    auto SaveFailure(std::string_view name, const fungl::Image& image) -> void
    {
        const std::filesystem::path file{std::format("blend-{}.png", name)};
        const auto saved = image.savePng(file);
        EXPECT_TRUE(saved) << saved.error().message;
        ADD_FAILURE() << "Captured frame saved to " << std::filesystem::current_path() / file;
    }

    // Compare the center of each box, starting at the first column.
    auto ExpectColumns(std::string_view name, const fungl::Image& image, std::span<const fungl::Color> colors) -> void
    {
        SCOPED_TRACE(name);
        bool matched{true};

        for (const auto& [column, color] : std::views::zip(std::views::iota(0), colors))
        {
            const auto x = static_cast<int>(ColumnX(column)) + (BoxSize.width / 2);
            const auto y = static_cast<int>(Row) + (BoxSize.height / 2);
            const auto pixel = image.getPixel(x, y);
            ASSERT_TRUE(pixel) << pixel.error().message;
            const auto expected = ToPixel(color);
            EXPECT_TRUE(Near(*pixel, expected)) << "Column " << column << " is " << Describe(*pixel) << ", expected " << Describe(expected);
            matched = matched && Near(*pixel, expected);
        }

        if (!matched)
        {
            SaveFailure(name, image);
        }
    }

    auto ExpectFrame(std::string_view name, const fungl::Window& window, std::span<const fungl::Color> colors) -> void
    {
        const auto image = test::CaptureFrame(window);
        ASSERT_TRUE(image) << image.error().message;
        ExpectColumns(name, *image, colors);
    }

    [[nodiscard]] auto SourceTexture() -> std::expected<fungl::Texture, fungl::Error>
    {
        return fungl::Image::create({.width = 1, .height = 1}, SourceTexel)
            .and_then([](const fungl::Image& image) { return fungl::Texture::create(image); });
    }

    [[nodiscard]] auto SourceSprite(const fungl::Texture& texture, int column) -> fungl::Sprite
    {
        return {.texture = texture, .position = {.x = ColumnX(column), .y = Row}, .size = BoxSize};
    }

    // A retained layout is uploaded once and then drawn with each mode in turn.
    auto ExpectRetainedBlends(std::string_view name, fungl::Window& window, const fungl::RenderList& list) -> void
    {
        SCOPED_TRACE(name);
        const std::array modes{fungl::RenderState{}, fungl::RenderState{.blend = fungl::BlendMode::Additive}, fungl::RenderState{}};
        const std::array expected{Alpha(Source), Additive(Source), Alpha(Source)};

        for (const auto& [frame, state, color] : std::views::zip(std::views::iota(0), modes, expected))
        {
            SCOPED_TRACE(frame);
            window.clear(Background);
            window.draw(list, state);
            ASSERT_TRUE(window.display());

            if (frame != 0)
            {
                EXPECT_EQ(test::LastRenderStats(window).uploads, 0UZ);
            }

            ExpectFrame(name, window, std::array{color});
        }
    }
}

GPU_TEST(BlendMode, AddsOrBlendsFillsAndClampsTheSum)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    constexpr fungl::Color bright{.r = 1.0F, .g = 0.2F, .b = 0.2F};
    window->clear(Background);
    window->draw(Box(0), {.blend = fungl::BlendMode::Additive});
    window->draw(Box(1), {.blend = fungl::BlendMode::Alpha});
    window->draw(Box(2, bright), {.blend = fungl::BlendMode::Additive});
    ASSERT_TRUE(window->display());
    ExpectFrame("fills", *window, std::array{Additive(Source), Alpha(Source), Additive(bright)});
}

GPU_TEST(BlendMode, AddsSpritesAndTextWithoutTintingUncoveredPixels)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    const auto texture = SourceTexture();
    ASSERT_TRUE(texture) << texture.error().message;

    // The top left of the bitmap A is transparent, then the stroke starts.
    constexpr int labelX = 40;
    constexpr int labelY = 8;
    constexpr int strokeX = labelX + 2;
    fungl::Text label;
    label.text = "A";
    label.position = {.x = labelX, .y = labelY};
    label.color = Source;
    label.scale = 2;
    window->clear(Background);
    window->draw(SourceSprite(*texture, 0), {.blend = fungl::BlendMode::Additive});
    window->draw(label, {.blend = fungl::BlendMode::Additive});
    ASSERT_TRUE(window->display());
    const auto image = test::CaptureFrame(*window);
    ASSERT_TRUE(image) << image.error().message;
    ExpectColumns("sprite", *image, std::array{Additive(Source)});

    const auto background = image->getPixel(0, 0);
    const auto uncovered = image->getPixel(labelX, labelY);
    const auto covered = image->getPixel(strokeX, labelY);
    ASSERT_TRUE(background && uncovered && covered);
    EXPECT_EQ(*uncovered, *background) << Describe(*uncovered);
    EXPECT_TRUE(Near(*covered, ToPixel(Additive(Source)))) << Describe(*covered);

    if (*uncovered != *background || !Near(*covered, ToPixel(Additive(Source))))
    {
        SaveFailure("text", *image);
    }
}

GPU_TEST(BlendMode, InheritsThroughScopesAndViewportsAndCanBeReset)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    window->clear(Background);

    {
        const fungl::RenderScope glow{*window, {.blend = fungl::BlendMode::Additive}};
        window->draw(Box(0));
        window->draw(Box(1), {.blend = fungl::BlendMode::Alpha});

        {
            const fungl::Viewport pane{.position = {.x = ColumnX(2), .y = Row}, .size = BoxSize};
            const fungl::RenderScope nested{*window, {.viewport = pane}};
            window->draw(fungl::Rectangle{.size = BoxSize, .color = Source});
        }

        window->draw(Box(3), {.shader = fungl::ShaderBinding{}});
    }

    window->draw(Box(4));
    ASSERT_TRUE(window->display());
    ExpectFrame("inheritance", *window, std::array{Additive(Source), Alpha(Source), Additive(Source), Additive(Source), Alpha(Source)});
}

GPU_TEST(BlendMode, ChangesTheModeOfAnUneditedRetainedList)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    fungl::RenderList shapes;
    std::ignore = shapes.add(Box(0));
    ASSERT_NO_FATAL_FAILURE(ExpectRetainedBlends("retained-shapes", *window, shapes));

    const auto texture = SourceTexture();
    ASSERT_TRUE(texture) << texture.error().message;
    fungl::RenderList sprites;
    std::ignore = sprites.add(SourceSprite(*texture, 0));
    ASSERT_NO_FATAL_FAILURE(ExpectRetainedBlends("retained-sprites", *window, sprites));
}

GPU_TEST(BlendMode, FollowsSceneOverridesWithoutGeometryEdits)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    const auto shader = test::CreateEffect(*window, true);
    ASSERT_TRUE(shader) << shader.error().message;
    constexpr std::array redTint{1.0F, 0.0F, 0.0F, 1.0F};
    const auto red = shader->bind(std::as_bytes(std::span{redTint}));
    ASSERT_TRUE(red) << red.error().message;
    constexpr fungl::Color tinted{.r = Source.r, .g = 0, .b = 0, .a = Source.a};

    fungl::scene::Scene scene;
    const auto group = scene.addGroup(scene.root());
    ASSERT_TRUE(group);
    const auto first = scene.add(*group, Box(0));
    const auto second = scene.add(*group, Box(1));
    const auto outside = scene.add(scene.root(), Box(2));
    const auto shaded = scene.add(*group, Box(3));
    ASSERT_TRUE(first && second && outside && shaded);
    ASSERT_TRUE(scene.setShader(*shaded, *red));

    const auto present = [&](std::string_view name, std::span<const fungl::Color> colors, const fungl::RenderState& state = {})
    {
        window->clear(Background);
        window->draw(scene, state);
        ASSERT_TRUE(window->display());
        ExpectFrame(name, *window, colors);
    };
    const auto blendOf = [&](fungl::scene::NodeId id) -> std::optional<fungl::BlendMode>
    {
        const auto info = scene.node(id);
        EXPECT_TRUE(info);
        return info ? info->blend : std::nullopt;
    };

    ASSERT_NO_FATAL_FAILURE(present("scene-initial", std::array{Alpha(Source), Alpha(Source), Alpha(Source), Alpha(tinted)}));

    ASSERT_TRUE(scene.setBlend(*group, fungl::BlendMode::Additive));
    EXPECT_EQ(blendOf(*group), fungl::BlendMode::Additive);
    EXPECT_FALSE(blendOf(*first));
    ASSERT_NO_FATAL_FAILURE(present("scene-group", std::array{Additive(Source), Additive(Source), Alpha(Source), Additive(tinted)}));
    EXPECT_EQ(test::LastRenderStats(*window).uploads, 0UZ);

    ASSERT_TRUE(scene.setBlend(*second, fungl::BlendMode::Alpha));
    EXPECT_EQ(blendOf(*second), fungl::BlendMode::Alpha);
    ASSERT_NO_FATAL_FAILURE(present("scene-leaf", std::array{Additive(Source), Alpha(Source), Alpha(Source), Additive(tinted)}));

    ASSERT_TRUE(scene.setBlend(*second, std::nullopt));
    EXPECT_FALSE(blendOf(*second));
    ASSERT_NO_FATAL_FAILURE(present("scene-inherit", std::array{Additive(Source), Additive(Source), Alpha(Source), Additive(tinted)}));

    // Replacing an existing override updates the cached view in place.
    ASSERT_TRUE(scene.setBlend(*group, fungl::BlendMode::Alpha));
    ASSERT_NO_FATAL_FAILURE(present("scene-replace", std::array{Alpha(Source), Alpha(Source), Alpha(Source), Alpha(tinted)}));
    EXPECT_EQ(test::LastRenderStats(*window).uploads, 0UZ);
    ASSERT_TRUE(scene.setBlend(*group, fungl::BlendMode::Additive));
    ASSERT_NO_FATAL_FAILURE(present("scene-restore", std::array{Additive(Source), Additive(Source), Alpha(Source), Additive(tinted)}));

    ASSERT_TRUE(scene.setBlend(*shaded, fungl::BlendMode::Alpha));
    ASSERT_NO_FATAL_FAILURE(present("scene-shaded", std::array{Additive(Source), Additive(Source), Alpha(Source), Alpha(tinted)}));
    const auto info = scene.node(*shaded);
    ASSERT_TRUE(info);
    EXPECT_EQ(info->shader, *red);

    // A shader edit keeps the node's blend mode.
    constexpr std::array greenTint{0.0F, 1.0F, 0.0F, 1.0F};
    const auto green = shader->bind(std::as_bytes(std::span{greenTint}));
    ASSERT_TRUE(green) << green.error().message;
    constexpr fungl::Color greened{.r = 0, .g = Source.g, .b = 0, .a = Source.a};
    ASSERT_TRUE(scene.setShader(*shaded, *green));
    EXPECT_EQ(blendOf(*shaded), fungl::BlendMode::Alpha);
    ASSERT_NO_FATAL_FAILURE(present("scene-reshaded", std::array{Additive(Source), Additive(Source), Alpha(Source), Alpha(greened)}));
    ASSERT_TRUE(scene.setShader(*shaded, *red));
    ASSERT_TRUE(scene.setBlend(*shaded, std::nullopt));

    // A local override wins over the state of the submission.
    ASSERT_TRUE(scene.setBlend(*group, std::nullopt));
    ASSERT_TRUE(scene.setBlend(*second, fungl::BlendMode::Alpha));
    ASSERT_NO_FATAL_FAILURE(present("scene-submission", std::array{Additive(Source), Alpha(Source), Additive(Source), Additive(tinted)},
                                    {.blend = fungl::BlendMode::Additive}));

    ASSERT_TRUE(scene.setBlend(*second, std::nullopt));
    ASSERT_NO_FATAL_FAILURE(present("scene-reset", std::array{Alpha(Source), Alpha(Source), Alpha(Source), Alpha(tinted)}));
    EXPECT_EQ(test::LastRenderStats(*window).uploads, 0UZ);
}

GPU_TEST(BlendMode, AddsTheOutputOfACustomShader)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    const auto shader = test::CreateEffect(*window);
    ASSERT_TRUE(shader) << shader.error().message;
    constexpr std::array tint{0.5F, 1.0F, 0.5F, 1.0F};
    const auto binding = shader->bind(std::as_bytes(std::span{tint}));
    ASSERT_TRUE(binding) << binding.error().message;
    const auto texture = SourceTexture();
    ASSERT_TRUE(texture) << texture.error().message;
    constexpr fungl::Color tinted{.r = Source.r * tint[0], .g = Source.g * tint[1], .b = Source.b * tint[2], .a = Source.a};

    window->clear(Background);
    window->draw(Box(0), {.shader = *binding, .blend = fungl::BlendMode::Additive});
    window->draw(SourceSprite(*texture, 1), {.shader = *binding, .blend = fungl::BlendMode::Additive});
    window->draw(Box(2), {.shader = *binding});

    {
        // A blend override keeps the inherited shader.
        const fungl::RenderScope effect{*window, {.shader = *binding}};
        window->draw(Box(3), {.blend = fungl::BlendMode::Additive});
    }

    ASSERT_TRUE(window->display());
    ExpectFrame("shader", *window, std::array{Additive(tinted), Additive(tinted), Alpha(tinted), Additive(tinted)});
}

GPU_TEST(BlendMode, SplitsDrawsAndBindsOnlyWhereTheModeChanges)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    constexpr fungl::RenderState add{.blend = fungl::BlendMode::Additive};
    window->draw(Box(0), add);
    window->draw(Box(1), add);
    ASSERT_TRUE(window->display());
    EXPECT_EQ(test::LastRenderStats(*window).draws, 1UZ);
    EXPECT_EQ(test::LastRenderStats(*window).pipelineBinds, 1UZ);

    window->draw(Box(0), add);
    window->draw(Box(1), add);
    window->draw(Box(2));
    window->draw(Box(3), {.blend = fungl::BlendMode::Alpha});
    window->draw(Box(4), add);
    ASSERT_TRUE(window->display());
    EXPECT_EQ(test::LastRenderStats(*window).draws, 3UZ);
    EXPECT_EQ(test::LastRenderStats(*window).pipelineBinds, 3UZ);
}

GPU_TEST(BlendMode, KeepsTheModeWhenTheFrameIsReplayed)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    fungl::RenderList list;
    std::ignore = list.add(Box(1));
    window->clear(Background);
    window->draw(Box(0), {.blend = fungl::BlendMode::Additive});
    window->draw(list, {.blend = fungl::BlendMode::Additive});
    window->draw(Box(2));
    ASSERT_TRUE(window->display());
    const std::array expected{Additive(Source), Additive(Source), Alpha(Source)};
    ASSERT_NO_FATAL_FAILURE(ExpectFrame("replay-first", *window, expected));
    ASSERT_NO_FATAL_FAILURE(ExpectFrame("replay-second", *window, expected));

    constexpr fungl::Size resized{.width = 320, .height = 128};
    const auto image = test::CaptureFrame(*window, resized, resized);
    ASSERT_TRUE(image) << image.error().message;
    ExpectColumns("replay-resized", *image, expected);
}

GPU_TEST(BlendMode, KeepsEachModeWhenAnOptimizedGroupReorders)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    fungl::scene::Scene scene;
    constexpr int count = 6;
    std::vector<fungl::Color> expected;

    for (const auto column : std::views::iota(0, count))
    {
        const bool additive = column % 2 == 0;
        const auto leaf = scene.add(scene.root(), Box(column));
        ASSERT_TRUE(leaf);
        ASSERT_TRUE(scene.setBlend(*leaf, additive ? fungl::BlendMode::Additive : fungl::BlendMode::Alpha));
        expected.push_back(additive ? Additive(Source) : Alpha(Source));
    }

    window->clear(Background);
    window->draw(scene);
    ASSERT_TRUE(window->display());
    EXPECT_EQ(test::LastRenderStats(*window).pipelineBinds, static_cast<std::size_t>(count));
    ASSERT_NO_FATAL_FAILURE(ExpectFrame("painter", *window, expected));

    ASSERT_TRUE(scene.setRenderOrder(scene.root(), fungl::scene::RenderOrder::Optimized));
    window->clear(Background);
    window->draw(scene);
    ASSERT_TRUE(window->display());
    EXPECT_EQ(test::LastRenderStats(*window).pipelineBinds, 2UZ);
    ASSERT_NO_FATAL_FAILURE(ExpectFrame("optimized", *window, expected));
}
