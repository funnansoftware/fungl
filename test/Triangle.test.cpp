#include "Test.h"

import std;
import fungl;

namespace
{
    class Triangle : public ::testing::Test
    {
    protected:
        std::expected<fungl::Window, fungl::Error> window_{fungl::Window::create()};

        [[nodiscard]] auto draw(fungl::Size size) -> std::expected<void, fungl::Error>
        {
            constexpr float halfHeightRatio = 0.34f;
            constexpr fungl::Color background{0.035f, 0.05f, 0.105f};
            const auto [width, height] = size;
            const float x = static_cast<float>(width) * 0.5f;
            const float y = static_cast<float>(height) * 0.5f;
            const float halfHeight = static_cast<float>(std::min(width, height)) * halfHeightRatio;
            const float halfWidth = 2.0f * halfHeight / std::numbers::sqrt3_v<float>;

            window_->clear(background);
            window_->draw(fungl::Triangle{
                fungl::Vertex{x, y - halfHeight, {1.0f, 0.0f, 0.0f}},
                fungl::Vertex{x - halfWidth, y + halfHeight, {0.0f, 0.0f, 1.0f}},
                fungl::Vertex{x + halfWidth, y + halfHeight, {0.0f, 0.95f, 0.0f}},
            });
            return window_->display();
        }

    private:
        auto SetUp() -> void override
        {
            ASSERT_TRUE(window_) << window_.error().message;
            window_->handleEvent(
                [this](const fungl::EventWindow& event) -> std::expected<void, fungl::Error>
                {
                    if (event.type == fungl::EventWindow::Type::Closed)
                    {
                        window_->close();
                    }
                    else if (event.type == fungl::EventWindow::Type::RedrawRequested)
                    {
                        return window_->getSize().and_then([this](fungl::Size size) { return draw(size); });
                    }
                    return {};
                });
        }
    };
}

GPU_TEST_F(Triangle, PresentsColoredTriangle)
{
    // Exercise multiple swapchain images and return control to the test runner.
    constexpr int frameCount = 12;
    for (int frame = 0; frame < frameCount; ++frame)
    {
        const auto processed = window_->processEvents();
        ASSERT_TRUE(processed) << processed.error().message;
        ASSERT_TRUE(window_->isOpen());
        const auto size = window_->getSize();
        ASSERT_TRUE(size) << size.error().message;
        ASSERT_GT(size->width, 0);
        ASSERT_GT(size->height, 0);
        const auto presented = draw(*size);
        ASSERT_TRUE(presented) << presented.error().message;
    }

    window_->sendEvent(fungl::EventWindow{fungl::EventWindow::Type::Closed});
    ASSERT_TRUE(window_->processEvents());
    EXPECT_FALSE(window_->isOpen());
}
