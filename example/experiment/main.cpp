import std;
import fungl;
import fungl.scene;

auto main() -> int
{
    const auto fail = [](const fungl::Error& error)
    {
        std::cerr << error.message << '\n';
        return 1;
    };

    auto window = fungl::Window::create();

    if (!window)
    {
        return fail(window.error());
    }

    fungl::scene::Scene scene;

    // The root is a group. Both circles inherit its position.
    const auto root = scene.root();

    constexpr float circleRadius = 50.0F;
    const auto circle = scene.addGroup(root);
    std::ignore = scene.add(*circle, fungl::Circle{.radius = circleRadius, .color = {.r = 1.0F}});

    constexpr float subcircleRadius = 10.0F;
    const auto subcircle = scene.addGroup(*circle);
    std::ignore = scene.add(*subcircle, fungl::Circle{.radius = subcircleRadius, .color = {.g = 1.0F}});

    constexpr auto offset = fungl::Transform2D::translation({.x = 70.0F});
    std::ignore = scene.setTransform(*subcircle, offset);

    window->handleEvent(
        [&window](const fungl::EventWindow& event)
        {
            if (event.type == fungl::EventWindow::Type::Closed)
            {
                window->close();
            }
        });

    while (window->isOpen())
    {
        std::ignore = window->processEvents();

        const auto size = window->size();

        const auto [x, y] = *size / 2;
        const auto center = fungl::Transform2D::translation({.x = static_cast<float>(x), .y = static_cast<float>(y)});

        std::ignore = scene.setTransform(root, center);

        window->clear();
        window->draw(scene);

        std::ignore = window->display();
    }

    return 0;
}
