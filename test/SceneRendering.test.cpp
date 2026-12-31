#include "Test.h"

import std;
import fungl;
import fungl.scene;

#include "support/Effect.h"
#include "support/WindowTestAccess.h"

namespace
{
    auto ReportDifference(std::string_view name, const fungl::Image& actual, const fungl::Image& expected) -> void
    {
        auto diff = fungl::Image::create(actual.size());
        ASSERT_TRUE(diff) << diff.error().message;
        std::size_t changed{};

        for (auto&& [pixel, baseline, out] : std::views::zip(actual.pixels(), expected.pixels(), diff->pixels()))
        {
            if (pixel != baseline)
            {
                constexpr fungl::Pixel magenta{.r = 255, .b = 255};
                out = magenta;
                ++changed;
            }
        }

        double sum{};
        double squares{};
        double maximum{};

        for (const auto& [pixel, baseline] : std::views::zip(std::as_bytes(actual.pixels()), std::as_bytes(expected.pixels())))
        {
            const auto delta = std::abs(static_cast<double>(std::to_integer<int>(pixel) - std::to_integer<int>(baseline)));
            sum += delta;
            squares += delta * delta;
            maximum = std::max(maximum, delta);
        }

        const auto channels = static_cast<double>(expected.pixels().size_bytes());
        const auto save = [name](const fungl::Image& image, std::string_view suffix)
        {
            const std::filesystem::path file{std::format("scene-{}-{}.png", name, suffix)};
            const auto saved = image.savePng(file);
            EXPECT_TRUE(saved) << saved.error().message;
        };
        save(actual, "actual");
        save(expected, "flat");
        save(*diff, "diff");
        FAIL() << changed << " pixels differ, mean absolute channel delta " << sum / channels << ", RMS " << std::sqrt(squares / channels)
               << ", maximum " << maximum << ". See scene-" << name << "-*.png in " << std::filesystem::current_path();
    }

    // The flat reference uses hand-placed entries on the same GPU. Integer
    // coordinates and exact binary coefficients allow byte-for-byte comparison.
    auto CompareImages(std::string_view name, const std::expected<fungl::Image, fungl::Error>& actual,
                       const std::expected<fungl::Image, fungl::Error>& expected) -> void
    {
        SCOPED_TRACE(name);
        ASSERT_TRUE(actual) << actual.error().message;
        ASSERT_TRUE(expected) << expected.error().message;
        ASSERT_EQ(actual->size(), expected->size());
        const auto reference = expected->pixels();
        ASSERT_FALSE(std::empty(reference));
        constexpr auto minimumInk = 100;
        ASSERT_GT(std::ranges::count_if(reference, [clear = reference.front()](const auto& pixel) { return pixel != clear; }), minimumInk);

        if (!std::ranges::equal(actual->pixels(), reference))
        {
            ReportDifference(name, *actual, *expected);
        }
    }

    auto CompareFrames(std::string_view name, const fungl::Window& scene, const fungl::Window& flat, fungl::Size pixels = test::CaptureSize,
                       fungl::Size windowSize = test::CaptureSize) -> void
    {
        CompareImages(name, test::CaptureFrame(scene, windowSize, pixels), test::CaptureFrame(flat, windowSize, pixels));
    }

    [[nodiscard]] auto GreenEffect(const fungl::Window& window, bool reorderable) -> std::expected<fungl::ShaderBinding, fungl::Error>
    {
        const auto shader = test::CreateEffect(window, true, 16, reorderable);

        if (!shader)
        {
            return std::unexpected{shader.error()};
        }

        constexpr std::array green{0.0F, 1.0F, 0.0F, 1.0F};
        return shader->bind(std::as_bytes(std::span{green}));
    }

    auto DrawReference(fungl::Window& window, std::span<const fungl::Rectangle> boxes) -> void
    {
        for (const auto& box : boxes)
        {
            window.draw(box);
        }
    }

    constexpr float FirstRow = 8;
    constexpr float SecondRow = 40;
    constexpr fungl::Size StarSize{.width = 16, .height = 16};

    [[nodiscard]] auto Column(int index) -> float
    {
        constexpr float left = 8;
        constexpr float spacing = 24;
        return left + (spacing * static_cast<float>(index));
    }

    [[nodiscard]] auto Star(float x, float y, fungl::Color color) -> fungl::Rectangle
    {
        return {.position = {.x = x, .y = y}, .size = StarSize, .color = color};
    }

    [[nodiscard]] auto SolidTexture(fungl::Pixel pixel) -> std::expected<fungl::Texture, fungl::Error>
    {
        return fungl::Image::create({.width = 1, .height = 1}, pixel)
            .and_then([](const fungl::Image& image) { return fungl::Texture::create(image); });
    }

    auto AddStar(fungl::scene::Scene& scene, const fungl::Shader& program, std::span<const float> tint, float x) -> void
    {
        const auto binding = program.bind(std::as_bytes(tint));
        ASSERT_TRUE(binding);
        const auto leaf = scene.add(scene.root(), Star(x, FirstRow, {.r = 1, .g = 1, .b = 1}));
        ASSERT_TRUE(leaf);
        ASSERT_TRUE(scene.setShader(*leaf, *binding));
    }

    auto AddAlternatingPrograms(fungl::scene::Scene& scene, const fungl::Window& window) -> void
    {
        const auto first = test::CreateEffect(window, true, 16, true);
        const auto second = test::CreateEffect(window, true, 16, true);
        ASSERT_TRUE(first && second);
        constexpr std::array red{1.0F, 0.0F, 0.0F, 1.0F};
        constexpr std::array green{0.0F, 1.0F, 0.0F, 1.0F};
        ASSERT_TRUE(scene.setRenderOrder(scene.root(), fungl::scene::RenderOrder::Optimized));

        // Alternating programs share red for the first four leaves and green
        // for the last two. Grouping them doubles the number of uniform pushes.
        constexpr int count = 6;

        for (const auto i : std::views::iota(0, count))
        {
            const auto& program = i % 2 == 0 ? *first : *second;
            AddStar(scene, program, i < 4 ? red : green, Column(i));
        }
    }
}

GPU_TEST(Shader, NestedDrawsAndAQueuedSceneMatchTheFlatFrame)
{
    auto window = fungl::Window::create({.enableScreenshots = true});
    auto reference = fungl::Window::create();
    ASSERT_TRUE(window && reference);
    const auto shader = test::CreateEffect(*window);
    ASSERT_TRUE(shader) << shader.error().message;
    constexpr std::array red{1.0F, 0.0F, 0.0F, 1.0F};
    constexpr std::array green{0.0F, 1.0F, 0.0F, 1.0F};
    const auto a = shader->bind(std::as_bytes(std::span{red}));
    const auto b = shader->bind(std::as_bytes(std::span{green}));
    ASSERT_TRUE(a && b);
    fungl::scene::Scene scene;
    ASSERT_TRUE(scene.setShader(scene.root(), *b));
    ASSERT_TRUE(scene.add(scene.root(), fungl::Rectangle{.position = {24, 8}, .size = {24, 16}}));

    struct Composite
    {
        std::reference_wrapper<fungl::Window> target;
        std::reference_wrapper<const fungl::scene::Scene> scene;

        auto draw(fungl::DrawList& list) const -> void
        {
            constexpr fungl::Rectangle left{.position = {.x = 8, .y = 8}, .size = {.width = 24, .height = 16}};
            constexpr fungl::Rectangle middle{.position = {.x = 40, .y = 8}, .size = left.size};
            constexpr fungl::Rectangle right{.position = {.x = 56, .y = 8}, .size = left.size};
            list.draw(left);
            target.get().draw(scene.get());
            target.get().draw(middle, {.shader = fungl::ShaderBinding{}});
            list.draw(right);
        }
    };

    {
        const fungl::RenderScope scope{
            *window, {.viewport = fungl::Viewport{.position = {.x = 8, .y = 8}, .size = {.width = 72, .height = 32}}, .shader = *a}};
        window->draw(Composite{.target = *window, .scene = scene});
    }

    scene.clear();
    ASSERT_TRUE(window->display());
    constexpr fungl::Color redColor{.r = 1};
    const std::array expected{fungl::Rectangle{.position = {.x = 16, .y = 16}, .size = {.width = 16, .height = 16}, .color = redColor},
                              fungl::Rectangle{.position = {.x = 32, .y = 16}, .size = {.width = 16, .height = 16}, .color = {.g = 1}},
                              fungl::Rectangle{.position = {.x = 48, .y = 16}, .size = {.width = 16, .height = 16}},
                              fungl::Rectangle{.position = {.x = 64, .y = 16}, .size = {.width = 16, .height = 16}, .color = redColor}};
    DrawReference(*reference, expected);
    ASSERT_TRUE(reference->display());
    const auto screenshot = window->capture();
    ASSERT_TRUE(screenshot) << screenshot.error().message;
    const auto size = window->size();
    ASSERT_TRUE(size) << size.error().message;
    ASSERT_NO_FATAL_FAILURE(CompareImages("window-screenshot", screenshot, test::CaptureFrame(*reference, *size, screenshot->size())));
    ASSERT_NO_FATAL_FAILURE(CompareFrames("shader-restoration", *window, *reference));
    ASSERT_NO_FATAL_FAILURE(CompareFrames("shader-scaled", *window, *reference, {384, 192}));
}

GPU_TEST(Scene, OptimizedStarsReduceBindsWithoutRepackingOrMutatingQueuedDraws)
{
    using fungl::scene::RenderOrder;
    auto window = fungl::Window::create();
    auto reference = fungl::Window::create();
    ASSERT_TRUE(window && reference);
    const auto effect = GreenEffect(*window, true);
    ASSERT_TRUE(effect) << effect.error().message;
    constexpr fungl::Color red{.r = 1};
    constexpr fungl::Color green{.g = 1};
    constexpr fungl::Color white{.r = 1, .g = 1, .b = 1};
    fungl::scene::Scene scene;
    const auto stars = scene.addGroup(scene.root());
    ASSERT_TRUE(stars);
    std::vector<fungl::scene::NodeId> ids;

    for (const int i : std::views::iota(0, 5))
    {
        const bool tinted = i % 2 != 0;
        const auto x = Column(i);
        const auto star = scene.add(*stars, Star(x, FirstRow, tinted ? white : red));
        ASSERT_TRUE(star);
        ids.push_back(*star);

        if (tinted)
        {
            ASSERT_TRUE(scene.setShader(*star, *effect));
        }

        reference->draw(Star(x, FirstRow, tinted ? green : red));
    }

    window->draw(scene);
    ASSERT_TRUE(window->display());
    ASSERT_TRUE(reference->display());
    const auto painter = test::LastRenderStats(*window);
    EXPECT_EQ(painter.draws, 5UZ);
    EXPECT_EQ(painter.pipelineBinds, 5UZ);
    EXPECT_GT(painter.uploads, 0UZ);
    ASSERT_NO_FATAL_FAILURE(CompareFrames("stars-painter", *window, *reference));

    // Red ranges share a pipeline, but the green vertices between them
    // still occupy their original locations in the same resident buffer.
    ASSERT_TRUE(scene.setRenderOrder(*stars, RenderOrder::Optimized));
    window->draw(scene.renderList());
    ASSERT_TRUE(window->display());
    const auto optimized = test::LastRenderStats(*window);
    EXPECT_EQ(optimized.draws, painter.draws);
    EXPECT_EQ(optimized.pipelineBinds, 2UZ);
    EXPECT_EQ(optimized.uploads, 0UZ);
    EXPECT_EQ(optimized.passes, 1UZ);
    const auto children = scene.children(*stars);
    ASSERT_TRUE(children);
    EXPECT_EQ(*children, ids);
    ASSERT_NO_FATAL_FAILURE(CompareFrames("stars-optimized", *window, *reference));

    // Queue both schedules before display. Only the second row loses its
    // first green tint. The first row must still finish on the green pipeline.
    window->draw(scene);
    const auto before = test::LastSubmission(*window);
    ASSERT_TRUE(scene.setRenderOrder(*stars, RenderOrder::Painter));
    ASSERT_TRUE(scene.setShader(ids[1], std::nullopt));
    window->draw(scene, {.transform = {.ty = SecondRow - FirstRow}});
    const auto after = test::LastSubmission(*window);
    ASSERT_NE(before.geometry, nullptr);
    EXPECT_EQ(after.geometry, before.geometry);
    EXPECT_EQ(after.revision, before.revision);
    EXPECT_NE(after.views, before.views);
    scene.clear();

    for (const int i : std::views::iota(0, 5))
    {
        const auto x = Column(i);
        const auto color = i % 2 == 0 ? red : green;
        reference->draw(Star(x, FirstRow, color));
        reference->draw(Star(x, SecondRow, i == 1 ? white : color));
    }

    ASSERT_TRUE(window->display());
    ASSERT_TRUE(reference->display());
    EXPECT_EQ(test::LastRenderStats(*window).pipelineBinds, 5UZ);
    ASSERT_NO_FATAL_FAILURE(CompareFrames("stars-queued", *window, *reference));
    ASSERT_NO_FATAL_FAILURE(CompareFrames("stars-replay", *window, *reference, {384, 192}));
}

GPU_TEST(Scene, PicksTheVisibleSpriteAtEachPixelCenterAcrossNestedViews)
{
    constexpr fungl::Size size{.width = 64, .height = 48};
    constexpr fungl::Pixel red{.r = 255};
    constexpr fungl::Pixel blue{.b = 255};
    auto target = fungl::RenderTexture::create(size);
    const auto back = SolidTexture(red);
    const auto front = SolidTexture(blue);
    ASSERT_TRUE(target && back && front);
    fungl::scene::Scene scene;
    const auto card = scene.add(scene.root(), fungl::Sprite{.texture = *back, .position = {.x = 8, .y = 8}, .size = {.width = 20, .height = 14}});
    const auto pane = scene.addGroup(scene.root());
    ASSERT_TRUE(card && pane);
    const auto tile = scene.add(*pane, fungl::Sprite{.texture = *front, .size = StarSize});
    ASSERT_TRUE(tile);
    ASSERT_TRUE(scene.setTransform(*tile, {.tx = 10, .ty = 9}));
    ASSERT_TRUE(scene.setViewport(*pane, fungl::Viewport{.position = {.x = 20, .y = 10}, .size = {.width = 36, .height = 28}}));
    ASSERT_TRUE(scene.setCamera(*pane, fungl::Camera{.position = fungl::Point{.x = 14, .y = 12}, .zoom = 2}));
    target->clear();
    const fungl::RenderScope board{*target,
                                   {.transform = {.tx = 2, .ty = 2},
                                    .viewport = fungl::Viewport{.position = {.x = 8, .y = 4}, .size = {.width = 44, .height = 36}},
                                    .camera = fungl::Camera{.zoom = 2}}};
    const auto view = target->viewMapping();
    ASSERT_TRUE(view);
    target->draw(scene);
    ASSERT_TRUE(target->display());
    const auto frame = target->capture();
    ASSERT_TRUE(frame) << frame.error().message;
    EXPECT_EQ(scene.bounds(*tile, size, *view), (fungl::Bounds{.left = 38, .top = 22, .right = 52, .bottom = 40}));

    auto picked = fungl::Image::create(size);
    ASSERT_TRUE(picked);

    for (const auto y : std::views::iota(0, size.height))
    {
        for (const auto x : std::views::iota(0, size.width))
        {
            const fungl::Point center{.x = static_cast<float>(x) + 0.5F, .y = static_cast<float>(y) + 0.5F};

            if (const auto hit = scene.pick(center, size, *view))
            {
                ASSERT_TRUE(picked->setPixel(x, y, hit->id == *tile ? blue : red));
            }
        }
    }

    ASSERT_TRUE(std::ranges::contains(frame->pixels(), red));
    ASSERT_TRUE(std::ranges::contains(frame->pixels(), blue));

    if (!std::ranges::equal(frame->pixels(), picked->pixels()))
    {
        ReportDifference("picking", *frame, *picked);
    }
}

GPU_TEST(Viewport, ClipsSmoothRadarDrawsToBothCirclesAndBothViewportBounds)
{
    constexpr fungl::Size size{.width = 48, .height = 48};
    auto target = fungl::RenderTexture::create(size);
    ASSERT_TRUE(target) << target.error().message;
    constexpr fungl::Viewport outer{.position = {.x = 4, .y = 8},
                                    .size = {.width = 40, .height = 36},
                                    .mask = fungl::CircleMask{.center = {.x = 16.5F, .y = 16.5F}, .radius = 20}};
    constexpr fungl::Viewport inner{.position = {.x = 8, .y = -4},
                                    .size = {.width = 40, .height = 32},
                                    .mask = fungl::CircleMask{.center = {.x = 16.5F, .y = 20.5F}, .radius = 20}};
    constexpr fungl::Camera camera{.position = fungl::Point{.x = 10, .y = 8}, .zoom = 2};
    constexpr fungl::Rectangle sky{.position = {.x = -8, .y = -4}, .size = {.width = 32, .height = 28}, .color = {.b = 1}};
    constexpr fungl::Circle ring{.center = {.x = 6, .y = 10}, .radius = 7.5F, .color = {.a = 0}, .outline = {.color = {.g = 1}, .thickness = 1}};
    constexpr fungl::Line sweep{.start = {.x = -4, .y = 5.25F}, .end = {.x = 18, .y = 15.25F}, .color = {.r = 1}};

    // Render the zoomed instrument without clipping. The camera doubles world
    // coordinates relative to the inner origin, but neither mask moves with it.
    constexpr fungl::RenderState flat{.transform = {.xx = 2, .yy = 2, .tx = 12, .ty = 4}, .edges = fungl::EdgeMode::Smooth};
    target->draw(sky, flat);
    target->draw(ring, flat);
    target->draw(sweep, flat);
    ASSERT_TRUE(target->display());
    auto expected = target->capture();
    ASSERT_TRUE(expected) << expected.error().message;

    constexpr fungl::Bounds clip{.left = 12, .top = 8, .right = 44, .bottom = 36};
    constexpr fungl::Point left{.x = 20.5F, .y = 24.5F};
    constexpr fungl::Point right{.x = 28.5F, .y = 24.5F};
    constexpr float radius = 20;

    for (const auto y : std::views::iota(0, size.height))
    {
        for (const auto x : std::views::iota(0, size.width))
        {
            const fungl::Point center{.x = static_cast<float>(x) + 0.5F, .y = static_cast<float>(y) + 0.5F};

            if (!clip.contains(center) || fungl::Distance(center, left) > radius || fungl::Distance(center, right) > radius)
            {
                ASSERT_TRUE(expected->setPixel(x, y, {}));
            }
        }
    }

    ASSERT_TRUE(std::ranges::any_of(expected->pixels(), [](fungl::Pixel pixel) { return pixel.g != 0; }));
    ASSERT_TRUE(std::ranges::any_of(expected->pixels(), [](fungl::Pixel pixel) { return pixel.r != 0; }));
    constexpr fungl::RenderState panel{.viewport = outer, .edges = fungl::EdgeMode::Smooth};
    target->clear();

    {
        const fungl::RenderScope board{*target, panel};
        const fungl::RenderScope radar{*target, {.viewport = inner, .camera = camera}};
        target->draw(sky);
        target->draw(ring);
        target->draw(sweep);
    }

    ASSERT_TRUE(target->display());
    ASSERT_NO_FATAL_FAILURE(CompareImages("radar-immediate", target->capture(), expected));

    fungl::scene::Scene scene;
    ASSERT_TRUE(scene.setViewport(scene.root(), inner));
    ASSERT_TRUE(scene.setCamera(scene.root(), camera));
    ASSERT_TRUE(scene.add(scene.root(), sky));
    ASSERT_TRUE(scene.add(scene.root(), ring));
    ASSERT_TRUE(scene.add(scene.root(), sweep));
    target->clear();
    target->draw(scene, panel);
    ASSERT_TRUE(target->display());
    ASSERT_NO_FATAL_FAILURE(CompareImages("radar-retained", target->capture(), expected));
}

GPU_TEST(Viewport, PicksMovingTracksAtTheSamePixelCentersAsScaledReplay)
{
    constexpr fungl::Size logical{.width = 32, .height = 24};
    auto window = fungl::Window::create({.logicalSize = logical});
    ASSERT_TRUE(window) << window.error().message;
    const auto texture = SolidTexture({.r = 255});
    ASSERT_TRUE(texture);
    constexpr fungl::Viewport pane{
        .position = {.x = 4, .y = 2}, .size = {.width = 22, .height = 20}, .mask = fungl::CircleMask{.center = {.x = 9, .y = 10}, .radius = 8}};
    const fungl::ViewMapping view{logical, logical};
    fungl::scene::Scene scene;
    ASSERT_TRUE(scene.setViewport(scene.root(), pane));
    const auto track = scene.add(scene.root(), fungl::Sprite{.texture = *texture, .size = {.width = 8, .height = 10}});
    ASSERT_TRUE(track);

    // Fit with side margins and replay with twice as many horizontal pixels per window unit.
    constexpr fungl::Size size{.width = 80, .height = 48};
    constexpr fungl::Size pixels{.width = 160, .height = 48};

    for (const auto offset : {5.0F, 14.0F})
    {
        ASSERT_TRUE(scene.setTransform(*track, {.tx = offset, .ty = 5}));
        window->clear();
        window->draw(scene);
        ASSERT_TRUE(window->display());
        const auto frame = test::CaptureFrame(*window, size, pixels);
        ASSERT_TRUE(frame) << frame.error().message;
        ASSERT_TRUE(std::ranges::any_of(frame->pixels(), [](fungl::Pixel pixel) { return pixel.r != 0; }));

        for (int y = 0; y < pixels.height; ++y)
        {
            for (int x = 0; x < pixels.width; ++x)
            {
                const fungl::Point pointer{.x = (static_cast<float>(x) + 0.5F) / 2, .y = static_cast<float>(y) + 0.5F};
                const auto pixel = frame->getPixel(x, y);
                ASSERT_TRUE(pixel);
                ASSERT_EQ(pixel->r != 0, scene.pick(pointer, size, view).has_value()) << x << ", " << y;
            }
        }
    }
}

GPU_TEST(Scene, RenderTextureMatchesDirectDrawingWithTextAndMixedSprites)
{
    auto window = fungl::RenderWindow::create();
    auto reference = fungl::RenderWindow::create();
    auto layer = fungl::RenderTexture::create(test::CaptureSize);
    auto tile = fungl::RenderTexture::create(StarSize);
    ASSERT_TRUE(window && reference && layer && tile);
    const auto red = SolidTexture({.r = 255});
    const auto blue = SolidTexture({.b = 255});
    ASSERT_TRUE(red && blue);
    tile->clear({.g = 1});
    ASSERT_TRUE(tile->display());

    fungl::scene::Scene scene;
    ASSERT_TRUE(scene.setRenderOrder(scene.root(), fungl::scene::RenderOrder::Optimized));
    const std::array textures{*red, tile->texture(), *blue, tile->texture()};
    constexpr std::array colors{fungl::Color{.r = 1}, fungl::Color{.g = 1}, fungl::Color{.b = 1}, fungl::Color{.g = 1}};

    for (auto&& [index, texture, color] : std::views::zip(std::views::iota(0), textures, colors))
    {
        const auto x = Column(index);
        ASSERT_TRUE(scene.add(scene.root(), fungl::Sprite{.texture = texture, .position = {.x = x, .y = FirstRow}, .size = StarSize}));
        reference->draw(Star(x, FirstRow, color));
    }

    fungl::Text label;
    label.text = "RenderTexture";
    label.position = {.x = Column(0), .y = SecondRow};
    layer->draw(scene);
    layer->draw(label);
    ASSERT_TRUE(layer->display());
    window->draw(fungl::Sprite{.texture = layer->texture()});
    reference->draw(label);
    ASSERT_TRUE(window->display());
    ASSERT_TRUE(reference->display());
    CompareFrames("render-texture", *window, *reference);
}

GPU_TEST(Scene, GroupsSpriteTexturesUntilAMixedDrawableSplitsTheRun)
{
    auto window = fungl::Window::create();
    auto reference = fungl::Window::create();
    ASSERT_TRUE(window && reference);
    const auto red = SolidTexture({.r = 255});
    const auto green = SolidTexture({.g = 255});
    ASSERT_TRUE(red && green);
    fungl::scene::Scene scene;
    const auto root = scene.root();
    const auto sprite = [&](int index)
    {
        const auto x = Column(index);
        return fungl::Sprite{.texture = index % 2 == 0 ? *red : *green, .position = {.x = x, .y = FirstRow}, .size = StarSize};
    };

    for (const int i : std::views::iota(0, 5))
    {
        ASSERT_TRUE(scene.add(root, sprite(i)));
        reference->draw(sprite(i));
    }

    window->draw(scene);
    ASSERT_TRUE(window->display());
    ASSERT_TRUE(reference->display());
    const auto painter = test::LastRenderStats(*window);
    EXPECT_EQ(painter.textureBinds, 5UZ);
    EXPECT_EQ(painter.draws, 5UZ);
    ASSERT_NO_FATAL_FAILURE(CompareFrames("textures-painter", *window, *reference));
    ASSERT_TRUE(scene.setRenderOrder(root, fungl::scene::RenderOrder::Optimized));
    window->draw(scene);
    ASSERT_TRUE(window->display());
    const auto optimized = test::LastRenderStats(*window);
    EXPECT_EQ(optimized.textureBinds, 2UZ);
    EXPECT_EQ(optimized.pipelineBinds, 1UZ);
    EXPECT_EQ(optimized.draws, painter.draws);
    EXPECT_EQ(optimized.uploads, 0UZ);
    ASSERT_NO_FATAL_FAILURE(CompareFrames("textures-optimized", *window, *reference));

    // Replace the middle A with one leaf that draws a sprite then a blue
    // overlay. Neither neighboring pair can now reach the matching texture.
    struct Mixed
    {
        fungl::Sprite sprite;
        fungl::Rectangle overlay;

        auto draw(fungl::DrawList& list) const -> void
        {
            list.draw(sprite);
            list.draw(overlay);
        }
    };

    const auto children = scene.children(root);
    ASSERT_TRUE(children);
    ASSERT_EQ(std::size(*children), 5UZ);
    constexpr fungl::Rectangle overlay{.position = {.x = 64, .y = 8}, .size = {.width = 8, .height = 16}, .color = {.b = 1}};
    ASSERT_TRUE(scene.update((*children)[2], Mixed{sprite(2), overlay}));

    for (const int i : std::views::iota(0, 5))
    {
        reference->draw(sprite(i));
    }

    reference->draw(overlay);
    window->draw(scene);
    ASSERT_TRUE(window->display());
    ASSERT_TRUE(reference->display());
    const auto mixed = test::LastRenderStats(*window);
    EXPECT_EQ(mixed.draws, 6UZ);
    EXPECT_EQ(mixed.textureBinds, 5UZ);
    EXPECT_EQ(mixed.pipelineBinds, 3UZ);
    ASSERT_NO_FATAL_FAILURE(CompareFrames("textures-barrier", *window, *reference));
}

GPU_TEST(Scene, ValidatesOptimizedLeavesInPainterOrderBeforeGrouping)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    const auto fill = GreenEffect(*window, true);
    const auto texture = SolidTexture({.r = 255});
    ASSERT_TRUE(fill && texture);
    fungl::scene::Scene scene;
    const auto root = scene.root();
    ASSERT_TRUE(scene.setRenderOrder(root, fungl::scene::RenderOrder::Optimized));
    fungl::Text bad;
    bad.scale = 0;
    const auto text = scene.add(root, bad);
    const auto sprite = scene.add(root, fungl::Sprite{.texture = *texture, .size = {.width = 16, .height = 16}});
    ASSERT_TRUE(text && sprite);
    ASSERT_TRUE(scene.setShader(*sprite, *fill));
    window->draw(scene);
    const auto first = window->display();
    ASSERT_FALSE(first);
    EXPECT_EQ(first.error().code, fungl::ErrorCode::TextRenderingFailed);
    ASSERT_TRUE(scene.moveBefore(*sprite, *text));
    window->draw(scene);
    const auto second = window->display();
    ASSERT_FALSE(second);
    EXPECT_EQ(second.error().code, fungl::ErrorCode::IncompatibleShader);
}

GPU_TEST(Scene, OptimizedParentPreservesOpaqueAndTranslucentPainterSubgroups)
{
    auto window = fungl::Window::create();
    auto reference = fungl::Window::create();
    ASSERT_TRUE(window && reference);
    const auto effect = GreenEffect(*window, true);
    ASSERT_TRUE(effect) << effect.error().message;
    fungl::scene::Scene scene;
    const auto root = scene.root();
    ASSERT_TRUE(scene.setRenderOrder(root, fungl::scene::RenderOrder::Optimized));

    // Only the parent opts in. Each subgroup deliberately overlaps the last
    // red rectangle with green, so regrouping by pipeline would change pixels.
    for (const float alpha : {1.0F, 0.5F})
    {
        const auto row = scene.addGroup(root);
        ASSERT_TRUE(row);
        const float y = alpha == 1 ? 8.0F : 40.0F;
        const auto left = Star(8, y, {.r = 1, .a = alpha});
        const auto right = Star(24, y, {.r = 1, .a = alpha});
        ASSERT_TRUE(scene.add(*row, left));
        const auto middle = scene.add(*row, Star(16, y, {.r = 1, .g = 1, .b = 1, .a = alpha}));
        ASSERT_TRUE(middle);
        ASSERT_TRUE(scene.setShader(*middle, *effect));
        ASSERT_TRUE(scene.add(*row, right));
        reference->draw(left);
        const auto green = Star(16, y, {.g = 1, .a = alpha});
        reference->draw(green);
        reference->draw(right);
    }

    window->draw(scene);
    ASSERT_TRUE(window->display());
    ASSERT_TRUE(reference->display());
    EXPECT_EQ(test::LastRenderStats(*window).pipelineBinds, 5UZ);
    ASSERT_NO_FATAL_FAILURE(CompareFrames("painter-subgroups", *window, *reference));
}

GPU_TEST(Scene, RespectsUnknownEffectsAndCountsTheNeighborOutsideAnOptimizedGroup)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    const auto unknown = GreenEffect(*window, false);
    const auto safe = GreenEffect(*window, true);
    ASSERT_TRUE(unknown && safe);
    fungl::scene::Scene scene;
    const auto root = scene.root();
    const auto group = scene.addGroup(root);
    ASSERT_TRUE(group);
    ASSERT_TRUE(scene.setRenderOrder(*group, fungl::scene::RenderOrder::Optimized));
    ASSERT_TRUE(scene.add(*group, Star(8, 8, {.r = 1})));
    const auto middle = scene.add(*group, Star(32, 8, {.r = 1, .g = 1, .b = 1}));
    ASSERT_TRUE(middle);
    ASSERT_TRUE(scene.add(*group, Star(56, 8, {.r = 1})));
    ASSERT_TRUE(scene.setShader(*middle, *unknown));
    const auto check = [&](std::size_t binds)
    {
        window->draw(scene);
        ASSERT_TRUE(window->display());
        const auto stats = test::LastRenderStats(*window);
        EXPECT_EQ(stats.draws, 3UZ);
        EXPECT_EQ(stats.pipelineBinds, binds);
    };

    ASSERT_NO_FATAL_FAILURE(check(3));
    ASSERT_TRUE(scene.setShader(*middle, *safe));
    ASSERT_NO_FATAL_FAILURE(check(2));

    // A following immediate draw reuses the painter tail. Reordering would
    // save nothing in this pass, even though the scene alone benefits.
    window->draw(scene);
    const auto neighbor = Star(80, FirstRow, {.r = 1});
    window->draw(neighbor);
    ASSERT_TRUE(window->display());
    EXPECT_EQ(test::LastRenderStats(*window).pipelineBinds, 3UZ);

    // [A B A] A already merges the last two ranges. [A A B] A costs
    // the same three binds and would split that final draw in two.
    ASSERT_TRUE(scene.add(root, neighbor));
    ASSERT_NO_FATAL_FAILURE(check(3));
}

GPU_TEST(Scene, OptimizedRunGroups64KeysAndFallsBackToPainterAt65)
{
    auto window = fungl::Window::create();
    auto reference = fungl::Window::create();
    ASSERT_TRUE(window && reference);
    const auto shader = test::CreateEffect(*window, true, 16, true);
    ASSERT_TRUE(shader) << shader.error().message;
    fungl::scene::Scene scene;
    const auto root = scene.root();
    ASSERT_TRUE(scene.setRenderOrder(root, fungl::scene::RenderOrder::Optimized));

    // Two passes through the same 64 tints give 128 disjoint draws in one run.
    constexpr auto keys = 64UZ;
    constexpr auto draws = 2 * keys;

    for (const auto i : std::views::iota(0UZ, draws))
    {
        const std::array tint{static_cast<float>(i % keys) / static_cast<float>(keys), 1.0F, 0.0F, 1.0F};
        const auto binding = shader->bind(std::as_bytes(std::span{tint}));
        ASSERT_TRUE(binding);
        constexpr auto columns = 16UZ;
        const auto row = i / columns;
        const auto x = static_cast<float>(StarSize.width) * static_cast<float>(i % columns);
        const auto y = static_cast<float>(StarSize.height) * static_cast<float>(row);
        const auto leaf = scene.add(root, Star(x, y, {.r = 1, .g = 1, .b = 1}));
        ASSERT_TRUE(leaf);
        ASSERT_TRUE(scene.setShader(*leaf, *binding));
    }

    const auto checkGrouped = [&](std::size_t pushes)
    {
        window->draw(scene);
        ASSERT_TRUE(window->display());
        const auto stats = test::LastRenderStats(*window);
        EXPECT_EQ(stats.draws, draws);
        EXPECT_EQ(stats.pipelineBinds, 1UZ);
        EXPECT_EQ(stats.fragmentPushes, pushes);
    };
    const auto checkPainter = [&]
    {
        ASSERT_TRUE(scene.setRenderOrder(root, fungl::scene::RenderOrder::Painter));
        reference->draw(scene);
        ASSERT_TRUE(reference->display());
        EXPECT_EQ(test::LastRenderStats(*reference).fragmentPushes, draws);
        ASSERT_TRUE(scene.setRenderOrder(root, fungl::scene::RenderOrder::Optimized));
    };
    const auto check = [&](std::string_view name, std::size_t pushes)
    {
        ASSERT_NO_FATAL_FAILURE(checkGrouped(pushes));
        ASSERT_NO_FATAL_FAILURE(checkPainter());
        CompareFrames(name, *window, *reference);
    };

    ASSERT_NO_FATAL_FAILURE(check("keys-64", keys));

    // A new key on the final leaf must discard even the profitable prefix.
    const auto children = scene.children(root);
    ASSERT_TRUE(children);
    ASSERT_EQ(std::size(*children), draws);
    constexpr std::array blue{0.0F, 0.0F, 1.0F, 1.0F};
    const auto extra = shader->bind(std::as_bytes(std::span{blue}));
    ASSERT_TRUE(extra);
    ASSERT_TRUE(scene.setShader(children->back(), *extra));
    ASSERT_NO_FATAL_FAILURE(check("keys-65", draws));
    EXPECT_EQ(test::LastRenderStats(*window).uploads, 0UZ);
}

GPU_TEST(Scene, OptimizedProgramsFallBackToPainterWhenUniformSpaceIsTight)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window);
    fungl::scene::Scene scene;
    ASSERT_NO_FATAL_FAILURE(AddAlternatingPrograms(scene, *window));
    window->draw(scene);
    ASSERT_TRUE(window->display());
    const auto optimized = test::LastRenderStats(*window);
    EXPECT_EQ(optimized.pipelineBinds, 2UZ);
    EXPECT_EQ(optimized.fragmentPushes, 4UZ);
    const auto pixels = test::CaptureFrame(*window);
    ASSERT_TRUE(pixels);

    window->draw(scene);
    ASSERT_FALSE(test::SelectFragmentOrder(*window, 0));
    ASSERT_TRUE(test::SelectFragmentOrder(*window, 256));
    ASSERT_TRUE(window->display());
    const auto painter = test::LastRenderStats(*window);
    EXPECT_EQ(painter.pipelineBinds, 6UZ);
    EXPECT_EQ(painter.fragmentPushes, 2UZ);
    EXPECT_EQ(painter.uploads, 0UZ);
    const auto replay = test::CaptureFrame(*window);
    ASSERT_TRUE(replay);
    EXPECT_TRUE(std::ranges::equal(pixels->pixels(), replay->pixels()));
}

GPU_TEST(Scene, EmptyClipsSkipFragmentPushesAndDoNotHideTheNextVisibleBinding)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window);
    fungl::scene::Scene scene;
    ASSERT_NO_FATAL_FAILURE(AddAlternatingPrograms(scene, *window));
    const auto root = scene.root();

    const auto checkClipped = [&](fungl::Viewport pane, bool alwaysEmpty = true)
    {
        window->draw(scene, {.viewport = pane});
        // A pane outside the current window can become visible on replay.
        EXPECT_EQ(test::SelectFragmentOrder(*window, 0), alwaysEmpty);
        ASSERT_TRUE(window->display());
        const auto clipped = test::LastRenderStats(*window);
        EXPECT_EQ(clipped.draws, 0UZ);
        EXPECT_EQ(clipped.pipelineBinds, 0UZ);
        EXPECT_EQ(clipped.fragmentPushes, 0UZ);
    };
    const auto size = window->size();
    ASSERT_TRUE(size);
    const auto right = static_cast<float>(size->width);
    ASSERT_NO_FATAL_FAILURE(checkClipped({.position = {right, 0}, .size = {160, 32}}, false));
    ASSERT_NO_FATAL_FAILURE(checkClipped({.size = {0, 32}}));
    ASSERT_NO_FATAL_FAILURE(checkClipped({.size = {160, -1}}));
    ASSERT_TRUE(scene.setViewport(root, fungl::Viewport{.position = {0, 40}, .size = {160, 32}}));
    ASSERT_NO_FATAL_FAILURE(checkClipped({.size = {160, 32}}));

    // Clip just the sixth leaf (B green), then draw another A green. The
    // visible neighbor reuses A. Saving two binds would cost two pushes.
    ASSERT_TRUE(scene.setViewport(root, std::nullopt));
    const auto leaves = scene.children(root);
    ASSERT_TRUE(leaves && std::size(*leaves) == 6);
    const auto hidden = scene.addGroup(root);
    ASSERT_TRUE(hidden);
    ASSERT_TRUE(scene.setViewport(*hidden, fungl::Viewport{}));
    ASSERT_TRUE(scene.reparent(leaves->back(), *hidden));
    const auto next = scene.add(root, Star(152, 8, {.r = 1, .g = 1, .b = 1}));
    const auto previous = scene.node((*leaves)[4]);
    ASSERT_TRUE(next && previous && previous->shader);
    ASSERT_TRUE(scene.setShader(*next, previous->shader));
    window->draw(scene);
    ASSERT_TRUE(window->display());
    const auto tied = test::LastRenderStats(*window);
    EXPECT_EQ(tied.draws, 6UZ);
    EXPECT_EQ(tied.pipelineBinds, 5UZ);
    EXPECT_EQ(tied.fragmentPushes, 2UZ);
}

GPU_TEST(Scene, MatchesFlatPixelsAcrossOrderingEditsViewsAndRevisions)
{
    auto window = fungl::Window::create();
    auto reference = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    ASSERT_TRUE(reference) << reference.error().message;
    constexpr std::array pixels{fungl::Pixel{.r = 255}, fungl::Pixel{.g = 255}, fungl::Pixel{.b = 255}, fungl::Pixel{.r = 255, .g = 255}};
    const auto image = fungl::Image::create({.width = 2, .height = 2}, pixels);
    ASSERT_TRUE(image) << image.error().message;
    const auto texture = fungl::Texture::create(*image);
    ASSERT_TRUE(texture) << texture.error().message;
    constexpr fungl::Size flameSize{.width = 24, .height = 24};
    const fungl::Sprite flame{.texture = *texture, .size = flameSize};
    constexpr fungl::Rectangle hull{.size = {.width = 20, .height = 24}, .color = {.b = 1, .a = 0.5F}};
    constexpr fungl::Rectangle spark{.size = {.width = 22, .height = 20}, .color = {.r = 1, .a = 0.5F}};
    fungl::Text label;
    label.text = "A";
    label.scale = 2;

    fungl::scene::Scene scene;
    const auto root = scene.root();
    const auto ship = scene.addGroup(root);
    const auto effects = scene.addGroup(root);
    ASSERT_TRUE(ship && effects);
    const auto fire = scene.add(*ship, flame);
    const auto body = scene.add(*ship, hull);
    const auto title = scene.add(root, label);
    ASSERT_TRUE(fire && body && title);
    ASSERT_TRUE(scene.setTransform(root, {.tx = 4, .ty = 6}));
    ASSERT_TRUE(scene.setTransform(*ship, {.xx = 2, .tx = 8, .ty = 4}));
    ASSERT_TRUE(scene.setTransform(*effects, {.tx = 12, .ty = 4}));
    ASSERT_TRUE(scene.setTransform(*fire, {.tx = 2}));
    ASSERT_TRUE(scene.setTransform(*body, {.tx = 6, .ty = 4}));
    ASSERT_TRUE(scene.setTransform(*title, {.tx = 28, .ty = 12}));

    fungl::RenderList flat;
    const auto place = [&](const auto& object, fungl::Transform2D world) { EXPECT_TRUE(flat.setTransform(flat.add(object), world)); };
    const auto compare = [&](std::string_view name)
    {
        reference->draw(flat);
        flat.clear();
        const auto presented = window->display();
        ASSERT_TRUE(presented) << presented.error().message;
        const auto control = reference->display();
        ASSERT_TRUE(control) << control.error().message;
        CompareFrames(name, *window, *reference);
    };

    // Insert into an empty group before the existing label, then move that
    // group across two overlapping leaves. Their alpha makes the order visible.
    const auto light = scene.add(*effects, spark);
    ASSERT_TRUE(light);
    ASSERT_TRUE(scene.setTransform(*light, {.tx = 14, .ty = 6}));
    constexpr fungl::Transform2D flameWorld{.xx = 2, .tx = 16, .ty = 10};
    constexpr fungl::Transform2D hullWorld{.xx = 2, .tx = 24, .ty = 14};
    constexpr fungl::Transform2D sparkWorld{.tx = 30, .ty = 16};
    constexpr fungl::Transform2D labelWorld{.tx = 32, .ty = 18};
    window->draw(scene);
    place(flame, flameWorld);
    place(hull, hullWorld);
    place(spark, sparkWorld);
    place(label, labelWorld);
    ASSERT_NO_FATAL_FAILURE(compare("insert"));

    fungl::Text invalid;
    invalid.scale = 0;
    const auto broken = scene.add(root, invalid);
    ASSERT_TRUE(broken);
    ASSERT_TRUE(scene.setVisible(*broken, false));
    ASSERT_TRUE(scene.moveBefore(*effects, *ship));
    window->draw(scene);
    place(spark, sparkWorld);
    place(flame, flameWorld);
    place(hull, hullWorld);
    place(label, labelWorld);
    ASSERT_NO_FATAL_FAILURE(compare("move"));

    // Revealing the broken text rejects this frame and leaves the previous
    // ordering and transforms available for redraw.
    ASSERT_TRUE(scene.setVisible(*broken, true));
    window->draw(scene);
    const auto rejected = window->display();
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, fungl::ErrorCode::TextRenderingFailed);
    ASSERT_NO_FATAL_FAILURE(CompareFrames("redraw", *window, *reference));
    ASSERT_TRUE(scene.remove(*broken));

    // Reparenting preserves the flame's local translation but removes the
    // ship's scale. Draw this revision twice with an immediate overlay between.
    ASSERT_TRUE(scene.reparent(*fire, *effects));
    constexpr fungl::RenderState shift{.transform = {.tx = 8, .ty = 16}};
    constexpr fungl::RenderState turn{.transform = {.xx = 0, .xy = -1, .yx = 1, .yy = 0, .tx = 144}};
    constexpr fungl::Rectangle bar{.position = {.x = 24, .y = 36}, .size = {.width = 128, .height = 4}, .color = {.g = 1, .a = 0.5F}};
    window->draw(scene, shift);
    window->draw(bar);
    window->draw(scene, turn);
    constexpr fungl::Transform2D shiftedSpark{.tx = 38, .ty = 32};
    constexpr fungl::Transform2D shiftedFlame{.tx = 26, .ty = 26};
    constexpr fungl::Transform2D shiftedHull{.xx = 2, .tx = 32, .ty = 30};
    constexpr fungl::Transform2D shiftedLabel{.tx = 40, .ty = 34};
    place(spark, shiftedSpark);
    place(flame, shiftedFlame);
    place(hull, shiftedHull);
    place(label, shiftedLabel);
    place(bar, {});
    constexpr fungl::Transform2D turnedSpark{.xx = 0, .xy = -1, .yx = 1, .yy = 0, .tx = 128, .ty = 30};
    constexpr fungl::Transform2D turnedFlame{.xx = 0, .xy = -1, .yx = 1, .yy = 0, .tx = 134, .ty = 18};
    constexpr fungl::Transform2D turnedHull{.xx = 0, .xy = -1, .yx = 2, .yy = 0, .tx = 130, .ty = 24};
    constexpr fungl::Transform2D turnedLabel{.xx = 0, .xy = -1, .yx = 1, .yy = 0, .tx = 126, .ty = 32};
    place(spark, turnedSpark);
    place(flame, turnedFlame);
    place(hull, turnedHull);
    place(label, turnedLabel);

    // The reflected third draw uses a new revision. Clear before display so
    // all three views must come from the queued snapshots.
    ASSERT_TRUE(scene.remove(*effects));
    constexpr fungl::RenderState mirror{.transform = {.xx = -1, .tx = 252}};
    window->draw(scene, mirror);
    scene.clear();
    constexpr fungl::Transform2D mirroredHull{.xx = -2, .tx = 228, .ty = 14};
    constexpr fungl::Transform2D mirroredLabel{.xx = -1, .tx = 220, .ty = 18};
    place(hull, mirroredHull);
    place(label, mirroredLabel);
    ASSERT_NO_FATAL_FAILURE(compare("views"));
}

GPU_TEST(Scene, NestedViewsRestoreSiblingStateAndPreservePainterOrder)
{
    auto window = fungl::Window::create();
    auto reference = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    ASSERT_TRUE(reference) << reference.error().message;
    const auto image = fungl::Image::create({.width = 1, .height = 1}, fungl::Pixel{.r = 255});
    ASSERT_TRUE(image) << image.error().message;
    const auto texture = fungl::Texture::create(*image);
    ASSERT_TRUE(texture) << texture.error().message;
    const fungl::Sprite sprite{.texture = *texture, .size = {.width = 32, .height = 24}};
    constexpr fungl::Rectangle blue{.size = {.width = 64, .height = 32}, .color = {.b = 1, .a = 0.5F}};
    constexpr fungl::Rectangle green{.size = {.width = 28, .height = 32}, .color = {.g = 1, .a = 0.5F}};
    constexpr fungl::Rectangle marker{.size = {.width = 6, .height = 4}};

    // Three consecutive sprites share a texture. The camera replaces just the
    // view, then the inset starts fresh inside the clip of the outer window scope.
    fungl::scene::Scene scene;
    const auto root = scene.root();
    ASSERT_TRUE(scene.setTransform(root, {.tx = 2, .ty = 2}));
    ASSERT_TRUE(scene.add(root, sprite));
    const auto world = scene.addGroup(root);
    ASSERT_TRUE(world);
    ASSERT_TRUE(scene.setTransform(*world, {.tx = 4}));
    ASSERT_TRUE(scene.setCamera(*world, fungl::Camera{.position = fungl::Point{32, 32}}));
    ASSERT_TRUE(scene.add(*world, sprite));
    const auto inset = scene.addGroup(*world);
    ASSERT_TRUE(inset);
    ASSERT_TRUE(scene.setTransform(*inset, {.tx = 8, .ty = 4}));
    ASSERT_TRUE(scene.setViewport(*inset, fungl::Viewport{.position = {78, 36}, .size = {44, 20}}));
    ASSERT_TRUE(scene.add(*inset, sprite));
    ASSERT_TRUE(scene.add(*world, blue));
    ASSERT_TRUE(scene.add(root, green));

    // The outer pane ends at x=128 and the inset ends at y=68. The translucent
    // siblings overlap the sprites and each other after their respective restores.
    constexpr fungl::Color red{.r = 1};
    const std::array expected{fungl::Rectangle{.position = {.x = 36, .y = 24}, .size = sprite.size, .color = red},
                              fungl::Rectangle{.position = {.x = 56, .y = 28}, .size = sprite.size, .color = red},
                              fungl::Rectangle{.position = {.x = 102, .y = 52}, .size = {.width = 26, .height = 16}, .color = red},
                              fungl::Rectangle{.position = {.x = 56, .y = 28}, .size = blue.size, .color = blue.color},
                              fungl::Rectangle{.position = {.x = 36, .y = 24}, .size = green.size, .color = green.color},
                              fungl::Rectangle{.position = {.x = 28, .y = 18}, .size = marker.size}};
    DrawReference(*reference, expected);
    ASSERT_TRUE(reference->display());

    const fungl::RenderState outer{.transform = {.tx = 4, .ty = 2},
                                   .viewport = fungl::Viewport{.position = {.x = 16, .y = 12}, .size = {.width = 112, .height = 80}},
                                   .camera = fungl::Camera{.position = fungl::Point{.x = 48, .y = 36}}};
    constexpr fungl::RenderState scenePlacement{.transform = {.tx = 6, .ty = 4}};
    const auto submit = [&](const auto& source)
    {
        const fungl::RenderScope scope{*window, outer};
        window->draw(source, scenePlacement);
        window->draw(marker);
    };
    submit(scene);
    const auto submitted = test::LastSubmission(*window);
    EXPECT_EQ(submitted.textures, 1UZ);
    EXPECT_EQ(submitted.ranges, 5UZ);
    ASSERT_TRUE(window->display());
    ASSERT_NO_FATAL_FAILURE(CompareFrames("nested-views", *window, *reference));
    submit(scene.renderList());
    ASSERT_TRUE(window->display());
    ASSERT_NO_FATAL_FAILURE(CompareFrames("nested-list", *window, *reference));

    // Repeat the same traversal with window scopes, including the explicit
    // scene draw transform and the local transform on the root.
    reference->clear();

    {
        const fungl::RenderScope pane{*reference, outer};

        {
            const fungl::RenderScope placement{*reference, {.transform = {.tx = 8, .ty = 6}}};
            reference->draw(sprite);

            {
                const fungl::RenderScope camera{*reference,
                                                {.transform = {.tx = 4}, .camera = fungl::Camera{.position = fungl::Point{.x = 32, .y = 32}}}};
                reference->draw(sprite);
                constexpr fungl::RenderState insetView{
                    .transform = {.tx = 8, .ty = 4},
                    .viewport = fungl::Viewport{.position = {.x = 78, .y = 36}, .size = {.width = 44, .height = 20}}};
                reference->draw(sprite, insetView);
                reference->draw(blue);
            }

            reference->draw(green);
        }

        reference->draw(marker);
    }

    ASSERT_TRUE(reference->display());
    ASSERT_NO_FATAL_FAILURE(CompareFrames("nested-scopes", *window, *reference));
}

GPU_TEST(Scene, TwoViewsReuseGeometryUntilNestedEditsChangeBothPictures)
{
    constexpr fungl::Size extent{.width = 64, .height = 32};
    constexpr fungl::Viewport left{.size = {.width = 32, .height = 32}};
    constexpr fungl::Viewport right{.position = {.x = 32}, .size = left.size};
    auto target = fungl::RenderTexture::create(extent);
    auto flat = fungl::RenderTexture::create(extent);
    ASSERT_TRUE(target && flat);

    // A translucent foreground makes painter order visible in both panes.
    constexpr fungl::Color red{.r = 1};
    constexpr fungl::Color blue{.b = 1, .a = 0.5F};
    fungl::scene::Scene scene;
    const auto parent = scene.addGroup(scene.root());
    ASSERT_TRUE(parent);
    ASSERT_TRUE(scene.add(*parent, Star(8, FirstRow, red)));
    const auto child = scene.addGroup(*parent);
    ASSERT_TRUE(child);
    const auto leaf = scene.add(*child, Star(12, FirstRow, blue));
    ASSERT_TRUE(leaf);

    struct Placement
    {
        float backX;
        float frontX;
    };

    const auto check = [&](std::string_view name, float pan, Placement placement, bool changed)
    {
        SCOPED_TRACE(name);
        constexpr float center = 16;
        const fungl::Camera camera{.position = fungl::Point{.x = center + pan, .y = center}};
        target->clear();
        target->draw(scene, {.viewport = left});
        target->draw(scene, {.viewport = right, .camera = camera});
        ASSERT_TRUE(target->display());
        const auto stats = test::LastRenderStats(*target);
        EXPECT_EQ(stats.draws, 2UZ);

        // Both rectangles fit on one page shared by the two views.
        constexpr auto sceneBytes = 4UZ * sizeof(fungl::Triangle::Vertices);
        EXPECT_EQ(stats.uploads, changed ? 1UZ : 0UZ);
        EXPECT_EQ(stats.uploadBytes, stats.uploads * sceneBytes);

        flat->clear();

        for (const auto offset : {0.0F, right.position.x - pan})
        {
            flat->draw(Star(placement.backX + offset, FirstRow, red));
            flat->draw(Star(placement.frontX + offset, FirstRow, blue));
        }

        ASSERT_TRUE(flat->display());
        CompareImages(name, target->capture(), flat->capture());
    };

    constexpr Placement initial{.backX = 8, .frontX = 12};
    ASSERT_NO_FATAL_FAILURE(check("two-views-first", 4, initial, true));
    ASSERT_NO_FATAL_FAILURE(check("two-views-warm", 4, initial, false));
    ASSERT_NO_FATAL_FAILURE(check("two-views-pan", 8, initial, false));
    ASSERT_TRUE(scene.setTransform(*parent, {.tx = 4}));
    ASSERT_TRUE(scene.setTransform(*child, {.tx = -8}));
    ASSERT_TRUE(scene.setTransform(*leaf, {.tx = 2}));
    constexpr Placement edited{.backX = 12, .frontX = 10};
    ASSERT_NO_FATAL_FAILURE(check("two-views-edited", 8, edited, true));
    ASSERT_NO_FATAL_FAILURE(check("two-views-reused", 8, edited, false));
}

GPU_TEST(Scene, SubmittedViewsSurviveCameraEditsClearAndResize)
{
    auto window = fungl::Window::create();
    auto reference = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    ASSERT_TRUE(reference) << reference.error().message;
    fungl::scene::Scene scene;
    const auto root = scene.root();
    ASSERT_TRUE(scene.setViewport(root, fungl::Viewport{.position = {8, 8}, .size = {80, 64}}));
    ASSERT_TRUE(scene.setCamera(root, fungl::Camera{.position = fungl::Point{16, 16}, .zoom = 2}));
    ASSERT_TRUE(scene.setTransform(root, {.tx = 6, .ty = 4}));
    ASSERT_TRUE(scene.add(root, fungl::Rectangle{.size = {32, 24}}));

    constexpr fungl::RenderState left{.viewport = fungl::Viewport{.position = {.x = 12, .y = 16}, .size = {.width = 96, .height = 88}}};
    window->draw(scene, left);
    const auto first = test::LastSubmission(*window);
    ASSERT_TRUE(scene.setCamera(root, std::nullopt));
    constexpr fungl::RenderState right{.viewport = fungl::Viewport{.position = {.x = 136, .y = 16}, .size = {.width = 96, .height = 88}}};
    window->draw(scene.renderList(), right);
    const auto second = test::LastSubmission(*window);
    ASSERT_NE(first.geometry, nullptr);
    EXPECT_EQ(first.geometry, second.geometry);
    EXPECT_EQ(first.revision, second.revision);
    EXPECT_NE(first.views, second.views);
    scene.clear();
    ASSERT_TRUE(window->display());

    // The zoomed revision clips four pixels at its right edge. The second
    // revision uses the same root model at native scale.
    const std::array expected{fungl::Rectangle{.position = {.x = 40, .y = 32}, .size = {.width = 60, .height = 48}},
                              fungl::Rectangle{.position = {.x = 150, .y = 28}, .size = {.width = 32, .height = 24}}};
    DrawReference(*reference, expected);
    ASSERT_TRUE(reference->display());
    ASSERT_NO_FATAL_FAILURE(CompareFrames("view-revisions", *window, *reference));

    // A narrower root crops the second revision on replay. Ignore the live stack.
    const fungl::RenderScope empty{*window, {.viewport = fungl::Viewport{}}};
    ASSERT_NO_FATAL_FAILURE(CompareFrames("view-replay", *window, *reference, {320, 256}, {160, 128}));
}

GPU_TEST(Scene, ReusesViewsUntilTheInheritedStateOrLayoutChanges)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    fungl::scene::Scene scene;
    const auto root = scene.root();
    const auto left = scene.addGroup(root);
    const auto right = scene.addGroup(root);
    ASSERT_TRUE(left && right);
    constexpr fungl::Rectangle tile{.size = {.width = 16, .height = 16}};
    constexpr fungl::Camera zoom{.zoom = 2};
    const auto leaf = scene.add(*left, tile);
    ASSERT_TRUE(leaf && scene.add(*right, tile));
    ASSERT_TRUE(scene.setCamera(*left, zoom));
    ASSERT_TRUE(scene.setCamera(*right, zoom));
    const auto record = [&]
    {
        window->draw(scene);
        return test::LastSubmission(*window);
    };

    // Adjacent equivalent views merge, even when they come from different groups.
    const auto original = record();
    ASSERT_NE(original.views, nullptr);
    EXPECT_EQ(original.ranges, 1UZ);
    EXPECT_EQ(record().views, original.views);

    {
        const fungl::RenderScope scoped{*window, {.transform = {.tx = 8}}};
        const auto shifted = record();
        EXPECT_NE(shifted.views, original.views);
        EXPECT_EQ(shifted.geometry, original.geometry);
    }

    EXPECT_EQ(record().views, original.views);
    ASSERT_TRUE(scene.setCamera(*left, fungl::Camera{}));
    const auto changed = record();
    EXPECT_EQ(changed.ranges, 2UZ);
    EXPECT_EQ(changed.geometry, original.geometry);
    ASSERT_TRUE(scene.setTransform(*leaf, {.ty = 4}));
    const auto moved = record();
    EXPECT_EQ(moved.views, changed.views);
    EXPECT_NE(moved.revision, changed.revision);

    // A move between groups can change inheritance while preserving leaf order.
    ASSERT_TRUE(scene.reparent(*leaf, *right));
    EXPECT_EQ(record().ranges, 1UZ);
    ASSERT_TRUE(scene.reparent(*leaf, *left));
    EXPECT_EQ(record().ranges, 2UZ);
    ASSERT_TRUE(scene.setVisible(*left, false));
    EXPECT_EQ(record().ranges, 1UZ);
    ASSERT_TRUE(scene.setVisible(*left, true));
    EXPECT_EQ(record().ranges, 2UZ);
    ASSERT_TRUE(scene.remove(*left));
    EXPECT_EQ(record().ranges, 1UZ);
    ASSERT_TRUE(scene.setCamera(*right, std::nullopt));
    EXPECT_EQ(record().views, nullptr);
    EXPECT_TRUE(window->display());
}

GPU_TEST(Scene, ResolvesViewAndGeometryErrorsInPainterOrderEvenAtTheSameOffset)
{
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    fungl::scene::Scene scene;
    const auto root = scene.root();
    fungl::Text bad;
    bad.scale = 0;
    const auto text = scene.add(root, bad);
    const auto camera = scene.addGroup(root);
    ASSERT_TRUE(text && camera);
    // The local fields are finite. Their product overflows only during resolution.
    ASSERT_TRUE(scene.setCamera(*camera, fungl::Camera{.position = fungl::Point{4, 4}, .zoom = std::numeric_limits<float>::max()}));
    ASSERT_TRUE(scene.add(*camera, fungl::Rectangle{}));
    const auto check = [&](fungl::ErrorCode expected)
    {
        window->draw(scene);
        const auto frame = window->display();
        ASSERT_FALSE(frame);
        EXPECT_EQ(frame.error().code, expected);
    };

    ASSERT_NO_FATAL_FAILURE(check(fungl::ErrorCode::TextRenderingFailed));
    ASSERT_TRUE(scene.moveBefore(*camera, *text));
    ASSERT_NO_FATAL_FAILURE(check(fungl::ErrorCode::InvalidTransform));
    ASSERT_TRUE(scene.setVisible(*camera, false));
    ASSERT_NO_FATAL_FAILURE(check(fungl::ErrorCode::TextRenderingFailed));
    ASSERT_TRUE(scene.remove(*text));
    window->draw(scene);
    EXPECT_TRUE(window->display());
}

GPU_TEST(Viewport, FitsClipsAndRestoresAcrossTexturesAndRetainedViews)
{
    constexpr fungl::Size logical{.width = 96, .height = 64};
    auto window = fungl::Window::create({.logicalSize = logical});
    auto reference = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    ASSERT_TRUE(reference) << reference.error().message;
    constexpr std::array texel{fungl::Pixel{.r = 255}};
    const auto image = fungl::Image::create({.width = 1, .height = 1}, texel);
    ASSERT_TRUE(image) << image.error().message;
    const auto texture = fungl::Texture::create(*image);
    ASSERT_TRUE(texture) << texture.error().message;
    const fungl::Sprite sprite{.texture = *texture, .position = {.x = -8, .y = -8}, .size = {.width = 32, .height = 32}};
    constexpr fungl::Color blue{.b = 1};
    constexpr fungl::Color red{.r = 1};
    constexpr fungl::Color green{.g = 1};
    constexpr fungl::Color white{.r = 1, .g = 1, .b = 1};
    constexpr auto box = [](float x, float y, int w, int h, fungl::Color color)
    { return fungl::Rectangle{.position = {.x = x, .y = y}, .size = {.width = w, .height = h}, .color = color}; };
    const auto pane = [](float x)
    {
        constexpr fungl::Size extent{.width = 16, .height = 16};
        return fungl::RenderState{.viewport = fungl::Viewport{.position = {.x = x, .y = FirstRow}, .size = extent}};
    };

    // The fitted root occupies [32,224) horizontally. No paint may escape into the margins.
    constexpr auto background = box(-50, -50, 200, 200, blue);
    window->draw(background);

    // A single run of the same texture crosses three clip boundaries and an empty pane.
    const auto left = pane(8);
    constexpr float centerX = 32;
    const auto center = pane(centerX);
    window->draw(sprite, left);
    window->statePush(center);
    window->draw(sprite);
    window->statePop();
    window->draw(sprite, {.viewport = fungl::Viewport{}});

    {
        const fungl::RenderScope outer{*window, pane(56)};
        window->draw(sprite);
        const fungl::RenderScope inset{*window, {.viewport = fungl::Viewport{.position = {.x = 10, .y = 10}, .size = {.width = 20, .height = 20}}}};
        constexpr auto overlay = box(0, 0, 40, 40, white);
        window->draw(overlay);
    }

    fungl::scene::Scene scene;
    ASSERT_TRUE(scene.add(scene.root(), box(2, 2, 4, 8, green)));
    const fungl::RenderState view{.viewport = fungl::Viewport{.position = {.x = 8, .y = 36}, .size = {.width = 16, .height = 16}},
                                  .camera = fungl::Camera{.position = fungl::Point{.x = 4, .y = 4}, .zoom = 2}};
    window->draw(scene, view);

    {
        auto right = view;
        right.viewport->position.x = centerX;
        const fungl::RenderScope scope{*window, right};
        window->draw(scene);
    }

    constexpr auto marker = box(80, 56, 8, 4, white);
    window->draw(marker);

    constexpr std::array expected{box(32, 0, 192, 128, blue),  box(48, 16, 32, 32, red),   box(96, 16, 32, 32, red),    box(144, 16, 32, 32, red),
                                  box(164, 36, 12, 12, white), box(56, 80, 16, 24, green), box(104, 80, 16, 24, green), box(192, 112, 16, 8, white)};
    DrawReference(*reference, expected);
    ASSERT_TRUE(window->display());
    ASSERT_TRUE(reference->display());

    // A new live scope must not affect replay of the last frame.
    const fungl::RenderScope empty{*window, {.viewport = fungl::Viewport{}}};

    for (const auto size :
         {fungl::Size{.width = 256, .height = 128}, fungl::Size{.width = 384, .height = 192}, fungl::Size{.width = 512, .height = 256}})
    {
        ASSERT_NO_FATAL_FAILURE(CompareFrames("fitted", *window, *reference, size));
    }

    // At 192 x 128 the root fits exactly, so the previously empty corners fill in.
    const auto replay = test::CaptureFrame(*window, {.width = 192, .height = 128}, {.width = 384, .height = 192});
    ASSERT_TRUE(replay) << replay.error().message;
    EXPECT_EQ(replay->pixels().front(), (fungl::Pixel{.b = 255}));
    EXPECT_EQ(replay->pixels().back(), (fungl::Pixel{.b = 255}));
}

GPU_TEST(Viewport, SourceMovesWindowAndChangesStackAfterDrawCapturesItsState)
{
    auto window = fungl::Window::create();
    auto reference = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    ASSERT_TRUE(reference) << reference.error().message;
    std::optional<fungl::Window> moved;
    fungl::RenderList list;
    constexpr fungl::Rectangle square{.size = {.width = 64, .height = 64}, .color = {.r = 1}};
    std::ignore = list.add(square);

    struct Source
    {
        std::reference_wrapper<fungl::Window> original;
        std::reference_wrapper<std::optional<fungl::Window>> owner;
        std::reference_wrapper<const fungl::RenderList> geometry;

        [[nodiscard]] auto renderList() const -> const fungl::RenderList&
        {
            owner.get().emplace(std::move(original.get())).statePop();
            return geometry.get();
        }
    };

    constexpr fungl::Viewport clip{.position = {.x = 40, .y = 16}, .size = {.width = 24, .height = 32}};
    window->statePush({.viewport = clip});
    window->draw(Source{.original = *window, .owner = moved, .geometry = list});

    if (!moved)
    {
        FAIL() << "The source did not transfer the window";
    }

    ASSERT_TRUE(moved->display());
    reference->draw(fungl::Rectangle{.position = clip.position, .size = clip.size, .color = square.color});
    ASSERT_TRUE(reference->display());
    CompareFrames("moved-source", *moved, *reference);
}
