#include "Test.h"

import std;
import fungl;

#include "TestFont.h"
#include "support/TriangleWithBase.h"

namespace
{
    class Triangle : public ::testing::Test
    {
    protected:
        enum class Scene
        {
            Gradient,
            Grid,
            Clear
        };

        std::expected<fungl::Window, fungl::Error> window_{fungl::Window::create()};

        [[nodiscard]] auto draw(fungl::Size size, Scene scene = Scene::Gradient) -> std::expected<void, fungl::Error>
        {
            window_->clear({0.035f, 0.05f, 0.105f});

            if (scene == Scene::Gradient)
            {
                drawGradient(size);
            }
            else if (scene == Scene::Grid)
            {
                drawGrid(size);
            }

            return window_->display();
        }

    private:
        std::optional<fungl::Text> label_;
        std::optional<fungl::Texture> texture_;

        auto drawGrid(fungl::Size size) -> void
        {
            constexpr int columns = 32;
            constexpr int rows = 16;
            fungl::Rectangle cell{.size = {size.width / columns, size.height / rows}, .color = {1, 0, 0}};

            for (int row = 0; row < rows; ++row)
            {
                for (int column = 0; column < columns; ++column)
                {
                    cell.position = {static_cast<float>(column * size.width / columns), static_cast<float>(row * size.height / rows)};
                    window_->draw(cell);
                }
            }

            // The final cell turns purple only if both layers survive in submission order.
            cell.color = {0, 0, 1, 0.5f};
            window_->draw(cell);
        }

        auto drawSprites(fungl::Point position) -> void
        {
            constexpr fungl::Size size{64, 64};
            window_->draw(fungl::Rectangle{.position = position, .size = {112, 64}, .color = {0, 0, 0}});
            window_->draw(fungl::Sprite{.texture = *texture_, .position = position, .size = size});

            // Overlap the first sprite with a tinted copy of its translucent white texel.
            window_->draw(fungl::Sprite{
                .texture = *texture_,
                .position = {position.x + 48, position.y},
                .size = size,
                .source = {1, 1, 1, 1},
                .color = {1, 0.5f, 0.25f, 0.5f},
            });
            window_->draw(fungl::Rectangle{.position = {position.x + 76, position.y}, .size = {8, 64}, .color = {0, 1, 1}});

            // Rotate around an off-center origin so the tall result lines up with the panel.
            window_->draw(fungl::Sprite{
                .texture = *texture_,
                .position = {position.x - 32, position.y + 16},
                .size = {64, 40},
                .origin = {16, 8},
                .rotation = 90,
                .flipX = true,
            });
        }

        auto drawGradient(fungl::Size size) -> void
        {
            constexpr float halfHeightRatio = 0.34f;
            const auto [width, height] = size;
            const float x = static_cast<float>(width) * 0.5f;
            const float y = static_cast<float>(height) * 0.5f;
            const float extent = static_cast<float>(std::min(width, height));
            const float halfHeight = extent * halfHeightRatio;
            const float halfWidth = 2.0f * halfHeight / std::numbers::sqrt3_v<float>;

            // The translucent inset should show the background even at the corners.
            const fungl::Triangle triangle{
                fungl::Vertex{x, y - halfHeight, {1.0f, 0.0f, 0.0f}},
                fungl::Vertex{x - halfWidth, y + halfHeight, {0.0f, 0.0f, 1.0f}},
                fungl::Vertex{x + halfWidth, y + halfHeight, {0.0f, 0.95f, 0.0f}},
                fungl::Outline{.color = {1, 1, 1, 0.5f}, .thickness = extent * 0.02f},
            };

            const fungl::Rectangle base{
                .position = {x - halfWidth, static_cast<float>(height) * 0.9f},
                .size = {static_cast<int>(2.0f * halfWidth), height / 20},
                .color = {1.0f, 0.75f, 0.25f},
                .outline = {.color = {1, 0.25f, 0}, .thickness = extent * 0.015f},
                .radius = extent * 0.02f,
            };

            window_->draw(test::TriangleWithBase{triangle, base});

            const float left = x * 0.25f;
            const float radius = extent / 16;
            window_->draw(fungl::Line{
                .start = {left - radius, y * 0.5f + radius},
                .end = {left + radius, y * 0.5f - radius},
                .thickness = radius * 0.5f,
                .color = {1, 0.25f, 0.5f},
            });

            window_->draw(fungl::Circle{
                .center = {left, y},
                .radius = radius,
                .color = {0.25f, 1, 1},
                .outline = {.color = {0, 0.5f, 1}, .thickness = extent * 0.01f},
            });

            window_->draw(fungl::Ellipse{
                .center = {left, y * 1.5f},
                .radiusX = 2 * radius,
                .radiusY = radius,
                .color = {0.75f, 0.5f, 1},
                .outline = {.color = {1, 0.25f, 0.75f}, .thickness = extent * 0.02f},
            });

            drawSprites({x * 1.5f, y * 0.5f - 32});

            // Text must blend with the panel, then the underline must cover the descender.
            label_->position = {x * 1.5f, y - 32};
            window_->draw(fungl::Rectangle{.position = label_->position, .size = label_->size(), .color = {0, 0.25f, 0.5f}});
            window_->draw(*label_);
            window_->draw(fungl::Rectangle{.position = {label_->position.x, y - 3}, .size = {label_->size().width, 2}, .color = {0, 1, 1}});
        }

        auto SetUp() -> void override
        {
            ASSERT_TRUE(window_) << window_.error().message;
            const auto font = fungl::Font::create(test::fontData(), 32);
            ASSERT_TRUE(font) << font.error().message;
            auto label = fungl::Text::create(*font, u8"fungl\nT\u00E9st");
            ASSERT_TRUE(label) << label.error().message;
            label_.emplace(std::move(*label));
            label_->color = {1, 0.5f, 0, 0.5f};

            constexpr std::array pixels{
                fungl::Pixel{255, 0, 0},
                fungl::Pixel{0, 255, 0},
                fungl::Pixel{0, 0, 255},
                fungl::Pixel{255, 255, 255, 128},
            };

            const auto image = fungl::Image::create(fungl::Size{2, 2}, pixels);
            ASSERT_TRUE(image) << image.error().message;
            auto texture = fungl::Texture::create(*image);
            ASSERT_TRUE(texture) << texture.error().message;
            texture_.emplace(std::move(*texture));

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
    // Grow the batch to 1,026 triangles, clear without drawing, then reuse the buffer.
    constexpr std::array scenes{Scene::Gradient, Scene::Grid, Scene::Clear, Scene::Gradient};
    constexpr std::size_t frameCount = 3 * std::size(scenes);

    for (std::size_t frame = 0; frame < frameCount; ++frame)
    {
        const auto processed = window_->processEvents();
        ASSERT_TRUE(processed) << processed.error().message;
        ASSERT_TRUE(window_->isOpen());
        const auto size = window_->size();
        ASSERT_TRUE(size) << size.error().message;
        ASSERT_GT(size->width, 0);
        ASSERT_GT(size->height, 0);
        const auto presented = draw(*size, scenes[frame % std::size(scenes)]);
        ASSERT_TRUE(presented) << presented.error().message;
    }

    window_->sendEvent(fungl::EventWindow{fungl::EventWindow::Type::Closed});
    ASSERT_TRUE(window_->processEvents());
    EXPECT_FALSE(window_->isOpen());
}
