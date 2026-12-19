import std;
import fungl;

namespace
{
    auto draw(fungl::Window& window) -> void
    {
        const auto [width, height] = window.getSize();
        const float x = static_cast<float>(width) * 0.5f;
        const float y = static_cast<float>(height) * 0.5f;
        const float halfHeight = static_cast<float>(std::min(width, height)) * 0.34f;
        const float halfWidth = 2.0f * halfHeight / std::numbers::sqrt3_v<float>;

        window.clear({0.035f, 0.05f, 0.105f});
        window.draw(fungl::Triangle{
            fungl::Vertex{x, y - halfHeight, {1.0f, 0.32f, 0.42f}},
            fungl::Vertex{x - halfWidth, y + halfHeight, {0.28f, 0.38f, 1.0f}},
            fungl::Vertex{x + halfWidth, y + halfHeight, {0.08f, 0.95f, 0.83f}},
        });
        window.display();
    }
}

auto main() -> int
try
{
    fungl::Window window;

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

    while (window.isOpen())
    {
        window.processEvents();
        if (!window.isOpen())
        {
            break;
        }

        draw(window);
    }

    return 0;
}
catch (const std::exception& e)
{
    std::cerr << "Exception: " << e.what() << std::endl;
    return 1;
}
