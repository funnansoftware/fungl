#include "Test.h"

import std;
import fungl;
import fungl.scene;

#include "support/Effect.h"
#include "support/TestFont.h"
#include "support/TriangleWithBase.h"

namespace
{
    class Triangle : public ::testing::Test
    {
    protected:
        enum class Scene : std::uint8_t
        {
            Gradient,
            Grid,
            Clear,
            TextureRuns
        };

        auto present(Scene scene) -> void
        {
            const auto processed = window_->processEvents();
            ASSERT_TRUE(processed) << processed.error().message;
            ASSERT_TRUE(window_->isOpen());
            const auto size = window_->size();
            ASSERT_TRUE(size) << size.error().message;
            ASSERT_GT(size->width, 0);
            ASSERT_GT(size->height, 0);
            const auto presented = draw(*size, scene);
            ASSERT_TRUE(presented) << presented.error().message;

            if (scene == Scene::Grid)
            {
                checkGridScreenshot();
            }
        }

        auto closeWindow() -> void
        {
            window_->sendEvent(fungl::EventWindow{fungl::EventWindow::Type::Closed});
            ASSERT_TRUE(window_->processEvents());
            EXPECT_FALSE(window_->isOpen());
        }

    private:
        std::expected<fungl::RenderWindow, fungl::Error> window_{fungl::RenderWindow::create({.enableScreenshots = true})};
        std::optional<fungl::Text> label_;
        std::optional<fungl::Texture> texture_;
        fungl::RenderList level_;
        fungl::scene::Scene popup_;

        auto checkGridScreenshot() const -> void
        {
            // The canvas has already been handed to the compositor on WebGPU.
            const auto frame = window_->capture();
            ASSERT_TRUE(frame) << frame.error().message;
            constexpr fungl::Pixel red{.r = 255};
            EXPECT_EQ(frame->getPixel(0, 0), red);
        }

        [[nodiscard]] auto draw(fungl::Size size, Scene scene = Scene::Gradient) -> std::expected<void, fungl::Error>
        {
            constexpr fungl::Color background{.r = 0.035F, .g = 0.05F, .b = 0.105F};
            window_->clear(background);

            if (scene == Scene::Gradient)
            {
                drawGradient(size);
            }
            else if (scene == Scene::Grid)
            {
                drawGrid(size);
            }
            else if (scene == Scene::TextureRuns)
            {
                drawTextureRuns(size);
            }

            return window_->display();
        }

        auto drawGrid(fungl::Size size) -> void
        {
            constexpr int columns = 32;
            constexpr int rows = 16;
            fungl::Rectangle cell{.size = {.width = size.width / columns, .height = size.height / rows}, .color = {.r = 1, .g = 0, .b = 0}};

            for (int row = 0; row < rows; ++row)
            {
                for (int column = 0; column < columns; ++column)
                {
                    // Snap cell origins to whole pixels before converting to window coordinates.
                    const int x = (column * size.width) / columns;
                    const int y = (row * size.height) / rows;
                    cell.position = {.x = static_cast<float>(x), .y = static_cast<float>(y)};
                    window_->draw(cell);
                }
            }

            // The final cell turns purple only if both layers survive in submission order.
            constexpr fungl::Color translucentBlue{.b = 1, .a = 0.5F};
            cell.color = translucentBlue;
            window_->draw(cell);
        }

        auto drawTextureRuns(fungl::Size size) -> void
        {
            if (!texture_)
            {
                FAIL() << "The texture run scene requires a texture";
            }

            window_->draw(level_);

            // SDL's WebGPU backend rejects a frame that pushes uniforms for this many draws.
            constexpr int pairs = 2500;
            constexpr fungl::Size small{.width = 8, .height = 8};
            fungl::Sprite sprite{.texture = *texture_, .size = small, .source = {.x = 1, .y = 0, .width = 1, .height = 1}};
            fungl::Text letter;
            letter.text = "A";

            for (int i = 0; i < pairs; ++i)
            {
                window_->draw(sprite);
                window_->draw(letter);
            }

            // Only the last run reaches the bottom of the window.
            sprite.size = size;
            window_->draw(sprite);
        }

        auto drawSprites(fungl::Point position, const fungl::Texture& texture) -> void
        {
            constexpr fungl::Size size{.width = 64, .height = 64};
            const fungl::Rectangle panel{.position = position, .size = {.width = 112, .height = size.height}, .color = {.r = 0, .g = 0, .b = 0}};
            window_->draw(panel);

            // Cross both repeat seams. Flipping the 2 by 2 tile puts each texel back in its original quadrant.
            constexpr fungl::TextureRect seam{.x = 1, .y = -1, .width = 2, .height = 2};
            window_->draw(fungl::Sprite{.texture = texture, .position = position, .size = size, .source = seam, .flipX = true, .flipY = true});

            // Overlap the first sprite with a tinted copy of its translucent white texel.
            const fungl::Sprite tinted{
                .texture = texture,
                .position = {.x = position.x + 48, .y = position.y},
                .size = size,
                .source = {.x = 1, .y = 1, .width = 1, .height = 1},
                .color = {.r = 1, .g = 0.5F, .b = 0.25F, .a = 0.5F},
            };
            window_->draw(tinted);
            const fungl::Rectangle stripe{
                .position = {.x = position.x + 76, .y = position.y}, .size = {.width = 8, .height = 64}, .color = {.r = 0, .g = 1, .b = 1}};
            window_->draw(stripe);

            // The webview checks all four texels after an offscreen pass, including half-alpha white.
            auto layer = fungl::RenderTexture::create(texture.size());
            ASSERT_TRUE(layer) << layer.error().message;
            layer->clear({.a = 0});
            layer->draw(fungl::Sprite{.texture = texture});
            const auto rendered = layer->display();
            ASSERT_TRUE(rendered) << rendered.error().message;

            // Read both short rows back before sampling the same layer on screen.
            const auto captured = layer->capture();
            ASSERT_TRUE(captured) << captured.error().message;
            EXPECT_EQ(captured->size(), texture.size());
            constexpr std::array expected{fungl::Pixel{.r = 255}, fungl::Pixel{.g = 255}, fungl::Pixel{.b = 255},
                                          fungl::Pixel{.r = 255, .g = 255, .b = 255, .a = 128}};
            EXPECT_TRUE(std::ranges::equal(captured->pixels(), expected));

            // Rotate around an off-center origin so the tall result lines up with the panel.
            const fungl::Sprite rotated{
                .texture = layer->texture(),
                .position = {.x = position.x - 32, .y = position.y + 16},
                .size = {.width = 64, .height = 40},
                .origin = {.x = 16, .y = 8},
                .rotation = 90,
                .flipX = true,
            };
            window_->draw(rotated);
        }

        auto drawGradient(fungl::Size size) -> void
        {
            if (!label_ || !texture_)
            {
                FAIL() << "The gradient scene requires a label and a texture";
            }

            // The popup takes the layer that held the level in the previous frame.
            constexpr fungl::RenderState popupView{.transform = {.tx = 16, .ty = 8}};
            window_->draw(popup_, popupView);
            window_->draw(level_);

            auto& label = *label_;
            constexpr float halfHeightRatio = 0.34F;
            const auto [width, height] = size;
            const float x = static_cast<float>(width) * 0.5F;
            const float y = static_cast<float>(height) * 0.5F;
            const auto extent = static_cast<float>(std::min(width, height));
            const float halfHeight = extent * halfHeightRatio;
            const float halfWidth = 2.0F * halfHeight / std::numbers::sqrt3_v<float>;

            // The translucent inset should show the background even at the corners.
            const fungl::Triangle triangle{
                fungl::Vertex{.x = x, .y = y - halfHeight, .color = {.r = 1.0F, .g = 0.0F, .b = 0.0F}},
                fungl::Vertex{.x = x - halfWidth, .y = y + halfHeight, .color = {.r = 0.0F, .g = 0.0F, .b = 1.0F}},
                fungl::Vertex{.x = x + halfWidth, .y = y + halfHeight, .color = {.r = 0.0F, .g = 0.95F, .b = 0.0F}},
                fungl::Outline{.color = {.r = 1, .g = 1, .b = 1, .a = 0.5F}, .thickness = extent * 0.02F},
            };

            const fungl::Rectangle base{
                .position = {.x = x - halfWidth, .y = static_cast<float>(height) * 0.9F},
                .size = {.width = static_cast<int>(2.0F * halfWidth), .height = height / 20},
                .color = {.r = 1.0F, .g = 0.75F, .b = 0.25F},
                .outline = {.color = {.r = 1, .g = 0.25F, .b = 0}, .thickness = extent * 0.015F},
                .radius = extent * 0.02F,
            };

            window_->draw(test::TriangleWithBase{.triangle = triangle, .base = base});

            const float left = x * 0.25F;
            const float radius = extent / 16;
            const fungl::Line line{
                .start = {.x = left - radius, .y = (y * 0.5F) + radius},
                .end = {.x = left + radius, .y = (y * 0.5F) - radius},
                .thickness = radius * 0.5F,
                .color = {.r = 1, .g = 0.25F, .b = 0.5F},
            };
            window_->draw(line);

            const fungl::Circle circle{
                .center = {.x = left, .y = y},
                .radius = radius,
                .color = {.r = 0.25F, .g = 1, .b = 1},
                .outline = {.color = {.r = 0, .g = 0.5F, .b = 1}, .thickness = extent * 0.01F},
            };
            window_->draw(circle);

            const fungl::Ellipse ellipse{
                .center = {.x = left, .y = y * 1.5F},
                .radiusX = 2 * radius,
                .radiusY = radius,
                .color = {.r = 0.75F, .g = 0.5F, .b = 1},
                .outline = {.color = {.r = 1, .g = 0.25F, .b = 0.75F}, .thickness = extent * 0.02F},
            };
            window_->draw(ellipse);

            const float panelX = x * 1.5F;
            constexpr float panelHalfHeight = 32;
            drawSprites({.x = panelX, .y = (y / 2) - panelHalfHeight}, *texture_);

            // Text must blend with the panel, then the underline must cover the descender.
            label.position = {.x = panelX, .y = y - panelHalfHeight};
            const auto labelSize = label.size();
            ASSERT_TRUE(labelSize) << labelSize.error().message;
            const fungl::Rectangle panel{.position = label.position, .size = *labelSize, .color = {.r = 0, .g = 0.25F, .b = 0.5F}};
            window_->draw(panel);
            window_->draw(label);
            const fungl::Rectangle underline{
                .position = {.x = label.position.x, .y = y - 3}, .size = {.width = labelSize->width, .height = 2}, .color = {.r = 0, .g = 1, .b = 1}};
            window_->draw(underline);

            // Both snapshots must retain their own glyph after an in-place edit.
            constexpr int scale = 5;
            constexpr float rowOffset = 80;
            constexpr float columnOffset = 40;
            fungl::Text letter;
            letter.text = "A";
            letter.scale = scale;
            letter.position = {.x = panelX, .y = y + rowOffset};
            window_->draw(letter);
            letter.text.front() = 'B';
            letter.position.x += columnOffset;
            window_->draw(letter);
        }

    protected:
#ifdef __EMSCRIPTEN__
        auto checkFragmentBudget() -> void
        {
            const auto shader = test::CreateEffect(*window_, true, 16, true);
            ASSERT_TRUE(shader) << shader.error().message;
            constexpr std::array red{1.0F, 0.0F, 0.0F, 1.0F};
            constexpr std::array green{0.0F, 1.0F, 0.0F, 1.0F};
            const auto firstRed = shader->bind(std::as_bytes(std::span{red}));
            const auto firstGreen = shader->bind(std::as_bytes(std::span{green}));
            ASSERT_TRUE(firstRed && firstGreen);

            // With 256-byte offsets, the last 32 KiB binding fits at push 3,969.
            constexpr auto capacity = 3969UZ;
            const auto fill = [&](std::size_t count)
            {
                constexpr fungl::Rectangle box{.size = {8, 8}};

                for (const auto i : std::views::iota(0UZ, count))
                {
                    window_->draw(box, {.shader = i % 2 == 0 ? *firstGreen : *firstRed});
                }
            };

            fill(capacity + 1);
            const auto result = window_->display();
            ASSERT_FALSE(result);
            EXPECT_EQ(result.error().code, fungl::ErrorCode::PresentationFailed);

            // Leave exactly two pushes for the scene. The webview samples
            // all six disjoint boxes on both sides of the ordering decision.
            const auto presentRow = [&](const std::array<fungl::ShaderBinding, 6>& bindings)
            {
                fungl::scene::Scene scene;
                const auto root = scene.root();
                ASSERT_TRUE(scene.setRenderOrder(root, fungl::scene::RenderOrder::Optimized));

                for (const auto& [i, binding] : std::views::zip(std::views::iota(0), bindings))
                {
                    const float x = 16 * static_cast<float>(i);
                    const auto leaf = scene.add(root, fungl::Rectangle{.position = {x, 0}, .size = {16, 16}});
                    ASSERT_TRUE(leaf);
                    ASSERT_TRUE(scene.setShader(*leaf, binding));
                }

                window_->clear({.b = 1});
                fill(capacity - 2);
                window_->draw(scene, {.viewport = fungl::Viewport{.position = {16, 16}, .size = {96, 16}}});
                const auto presented = window_->display();
                ASSERT_TRUE(presented) << presented.error().message;
            };

            // Alternating parameters fit only after grouping by color.
            ASSERT_NO_FATAL_FAILURE(presentRow({*firstRed, *firstGreen, *firstRed, *firstGreen, *firstRed, *firstGreen}));

            // Grouping by program would push both colors twice. Only painter order fits.
            const auto other = test::CreateEffect(*window_, true, 16, true);
            ASSERT_TRUE(other) << other.error().message;
            const auto secondRed = other->bind(std::as_bytes(std::span{red}));
            const auto secondGreen = other->bind(std::as_bytes(std::span{green}));
            ASSERT_TRUE(secondRed && secondGreen);
            ASSERT_NO_FATAL_FAILURE(presentRow({*firstRed, *secondRed, *firstRed, *secondRed, *firstGreen, *secondGreen}));
        }

        auto rejectTooManyViews() -> void
        {
            // Exceed the last valid dynamic offset by one push. Reject before
            // uploading the repeated layers, then display the ordinary frames.
            constexpr auto excessiveViews = 3970UZ;

            for (auto i = 0UZ; i < excessiveViews; ++i)
            {
                window_->draw(level_, {.transform = {.tx = static_cast<float>(i % 2)}});
            }

            const auto result = window_->display();
            ASSERT_FALSE(result);
            EXPECT_EQ(result.error().code, fungl::ErrorCode::PresentationFailed);
        }
#endif

        auto prepareLabel() -> void
        {
            constexpr float fontSize = 32;
            const auto font = fungl::Font::create(test::FontData(), fontSize);
            ASSERT_TRUE(font) << font.error().message;
            auto label = fungl::Text::create(*font, u8" ungl\nT\u00E9st");
            ASSERT_TRUE(label) << label.error().message;
            label_.emplace(std::move(*label));
            // The sampled f stem must replace the blank even though the string length is unchanged.
            label_->text.front() = 'f';
            constexpr fungl::Color labelColor{.r = 1, .g = 0.5F, .b = 0, .a = 0.5F};
            label_->color = labelColor;
        }

        auto prepareTexture() -> void
        {
            // The WebGPU runner checks both rows of the right-edge update and the untouched left column.
            constexpr fungl::Size size{.width = 2, .height = 2};
            constexpr std::array initial{fungl::Pixel{.r = 255}, fungl::Pixel{}, fungl::Pixel{.b = 255}, fungl::Pixel{}};
            const auto image = fungl::Image::create(size, initial);
            ASSERT_TRUE(image) << image.error().message;
            auto texture = fungl::Texture::create(*image, {.wrap = fungl::TextureWrap::Repeat});
            ASSERT_TRUE(texture) << texture.error().message;

            constexpr std::array right{fungl::Pixel{}, fungl::Pixel{.g = 255}, fungl::Pixel{}, fungl::Pixel{.r = 255, .g = 255, .b = 255, .a = 128}};
            const auto source = fungl::Image::create(size, right);
            ASSERT_TRUE(source) << source.error().message;
            const auto updated = texture->update(*source, {.x = 1, .width = 1, .height = size.height});
            ASSERT_TRUE(updated) << updated.error().message;
            texture_.emplace(std::move(*texture));
        }

        auto prepareLayers() -> void
        {
            // The browser samples both white boxes as magenta only if the
            // popup keeps this binding after the local shader goes away.
            const auto shader = test::CreateEffect(*window_, true);
            ASSERT_TRUE(shader) << shader.error().message;
            constexpr std::array magenta{1.0F, 0.0F, 1.0F, 1.0F};
            const auto binding = shader->bind(std::as_bytes(std::span{magenta}));
            ASSERT_TRUE(binding) << binding.error().message;
            ASSERT_TRUE(popup_.setShader(popup_.root(), *binding));

            // The level covers the left half of the popup's first box.
            constexpr fungl::Rectangle player{.position = {.x = 8, .y = 8}, .size = {.width = 16, .height = 16}, .color = {.r = 0, .g = 1, .b = 1}};
            constexpr fungl::Rectangle title{.size = {.width = 16, .height = 16}};
            std::ignore = level_.add(player);
            ASSERT_TRUE(popup_.add(popup_.root(), title));
            const auto button = popup_.add(popup_.root(), title);
            ASSERT_TRUE(button);
            constexpr fungl::Point buttonOffset{.x = 24};
            ASSERT_TRUE(popup_.setTransform(*button, fungl::Transform2D::translation(buttonOffset)));
        }

        auto SetUp() -> void override
        {
            ASSERT_TRUE(window_) << window_.error().message;
            prepareLabel();
            prepareTexture();
            prepareLayers();

            window_->handleEvent(
                [this](const fungl::EventWindow& event) -> std::expected<void, fungl::Error>
                {
                    if (event.type == fungl::EventWindow::Type::Closed)
                    {
                        window_->close();
                    }
                    else if (event.type == fungl::EventWindow::Type::RedrawRequested)
                    {
                        return window_->size().and_then([this](fungl::Size size) { return draw(size); });
                    }

                    return {};
                });
        }
    };
}

GPU_TEST_F(Triangle, PresentsColoredTriangle)
{
#ifdef __EMSCRIPTEN__
    ASSERT_NO_FATAL_FAILURE(rejectTooManyViews());
    ASSERT_NO_FATAL_FAILURE(checkFragmentBudget());
#endif

    // Grow the batch to 1,026 triangles, clear without drawing, switch textures 5,000 times, then reuse the buffer.
    constexpr std::array scenes{Scene::Gradient, Scene::Grid, Scene::Clear, Scene::TextureRuns};

    // Repeat the cycle three times. The WebGPU runner samples the last frame, so finish on the gradient.
    constexpr auto frames = (3 * std::size(scenes)) + 1;

    for (std::size_t frame = 0; frame < frames; ++frame)
    {
        ASSERT_NO_FATAL_FAILURE(present(scenes[frame % std::size(scenes)]));
    }

    closeWindow();
}
