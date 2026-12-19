#include "Test.h"

import std;
import fungl;

namespace
{
    class Triangle : public ::testing::Test
    {
    protected:
        fungl::Window window_;

        auto draw() -> void
        {
            constexpr float halfHeightRatio = 0.34f;
            constexpr fungl::Color background{0.035f, 0.05f, 0.105f};
            const auto [width, height] = window_.getSize();
            const float x = static_cast<float>(width) * 0.5f;
            const float y = static_cast<float>(height) * 0.5f;
            const float halfHeight = static_cast<float>(std::min(width, height)) * halfHeightRatio;
            const float halfWidth = 2.0f * halfHeight / std::numbers::sqrt3_v<float>;

            window_.clear(background);
            window_.draw(fungl::Triangle{
                fungl::Vertex{x, y - halfHeight, {1.0f, 0.0f, 0.0f}},
                fungl::Vertex{x - halfWidth, y + halfHeight, {0.0f, 0.0f, 1.0f}},
                fungl::Vertex{x + halfWidth, y + halfHeight, {0.0f, 0.95f, 0.0f}},
            });
            window_.display();
        }

    private:
        auto SetUp() -> void override
        {
            ASSERT_TRUE(window_.isOpen());
            window_.handleEvent(
                [this](const fungl::EventWindow& event)
                {
                    if (event.type == fungl::EventWindow::Type::Closed)
                    {
                        window_.close();
                    }
                    else if (event.type == fungl::EventWindow::Type::RedrawRequested)
                    {
                        draw();
                    }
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
        window_.processEvents();
        ASSERT_TRUE(window_.isOpen());
        const auto size = window_.getSize();
        ASSERT_GT(size.width, 0);
        ASSERT_GT(size.height, 0);
        draw();
    }

    window_.sendEvent(fungl::EventWindow{fungl::EventWindow::Type::Closed});
    window_.processEvents();
    EXPECT_FALSE(window_.isOpen());
}
