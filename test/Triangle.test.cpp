#include <gtest/gtest.h>

import std;
import fungl;

namespace
{
    auto draw(fungl::Window& window) -> void
    {
        constexpr float halfHeightRatio = 0.34f;
        constexpr fungl::Color background{0.035f, 0.05f, 0.105f};
        const auto [width, height] = window.getSize();
        const float x = static_cast<float>(width) * 0.5f;
        const float y = static_cast<float>(height) * 0.5f;
        const float halfHeight = static_cast<float>(std::min(width, height)) * halfHeightRatio;
        const float halfWidth = 2.0f * halfHeight / std::numbers::sqrt3_v<float>;

        window.clear(background);
        window.draw(fungl::Triangle{
            fungl::Vertex{x, y - halfHeight, {1.0f, 0.0f, 0.0f}},
            fungl::Vertex{x - halfWidth, y + halfHeight, {0.0f, 0.0f, 1.0f}},
            fungl::Vertex{x + halfWidth, y + halfHeight, {0.0f, 0.95f, 0.0f}},
        });
        window.display();
    }
}

TEST(Triangle, PresentsColoredTriangle)
{
    fungl::Window window;
    ASSERT_TRUE(window.isOpen());

    window.handleEvent(
        [&window](const fungl::EventWindow& e)
        {
            if (e.type == fungl::EventWindow::Type::Closed)
            {
                window.close();
            }
            else if (e.type == fungl::EventWindow::Type::RedrawRequested)
            {
                draw(window);
            }
        });

    // Exercise multiple swapchain images and return control to the test runner.
    constexpr int frameCount = 12;
    for (int frame = 0; frame < frameCount; ++frame)
    {
        window.processEvents();
        ASSERT_TRUE(window.isOpen());
        const auto size = window.getSize();
        ASSERT_GT(size.width, 0);
        ASSERT_GT(size.height, 0);
        draw(window);
    }

    window.sendEvent(fungl::EventWindow{fungl::EventWindow::Type::Closed});
    window.processEvents();
    EXPECT_FALSE(window.isOpen());
}
