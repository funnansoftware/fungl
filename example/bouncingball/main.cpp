import std;
import fungl;

namespace
{
    // Clamp the position and point the velocity back into the window on impact.
    [[nodiscard]] auto Bounce(float& position, float& velocity, float radius, int extent) -> bool
    {
        const float edge = static_cast<float>(extent) - radius;

        if (position < radius || position > edge)
        {
            velocity = position < radius ? std::abs(velocity) : -std::abs(velocity);
            position = std::clamp(position, radius, edge);
            return true;
        }

        return false;
    }
}

auto main() -> int
try
{
    auto window = fungl::Window::create();

    if (!window)
    {
        std::cerr << window.error().message << '\n';
        return 1;
    }

    constexpr std::array colors{
        fungl::Color{.r = 0.18F, .g = 0.94F, .b = 0.82F},
        fungl::Color{.r = 1, .g = 0.73F, .b = 0.2F},
        fungl::Color{.r = 1, .g = 0.34F, .b = 0.47F},
        fungl::Color{.r = 0.65F, .g = 0.5F, .b = 1},
    };
    constexpr fungl::Color background{.r = 0.04F, .g = 0.06F, .b = 0.13F};
    constexpr fungl::Color highlight{.r = 1, .g = 1, .b = 1, .a = 0.8F};
    constexpr fungl::Point start{.x = 100, .y = 100};
    constexpr fungl::Point initialVelocity{.x = 420, .y = 270};
    constexpr float highlightRatio = 0.2F;
    constexpr float maxRadius = 40;
    constexpr float fade = 0.7F;
    constexpr int trailLength = 10;
    constexpr auto sampleInterval = std::chrono::milliseconds{50};
    constexpr float maxTimeStep = 0.05F;
    std::size_t color = 0;
    fungl::Circle ball{.center = start, .color = colors.front()};
    auto velocity = initialVelocity;
    std::array<fungl::Circle, trailLength> trail{};
    using Clock = std::chrono::steady_clock;
    auto previous = Clock::now();
    auto lastSample = previous;

    const auto drawBall = [&] [[nodiscard]] -> std::expected<void, fungl::Error>
    {
        auto size = window->size();

        if (!size)
        {
            return std::unexpected{std::move(size.error())};
        }

        // Cap the time step so a pause during a resize won't send the ball across the window.
        const auto now = Clock::now();
        const float seconds = std::min(maxTimeStep, std::chrono::duration<float>{now - previous}.count());
        previous = now;

        // Leave room to bounce even when the window is very small.
        const auto shorterSide = static_cast<float>(std::min(size->width, size->height));
        ball.radius = std::min(maxRadius, shorterSide / 4);
        ball.center.x += velocity.x * seconds;
        ball.center.y += velocity.y * seconds;
        const bool hitX = Bounce(ball.center.x, velocity.x, ball.radius, size->width);
        const bool hitY = Bounce(ball.center.y, velocity.y, ball.radius, size->height);

        if (hitX || hitY)
        {
            color = (color + 1) % std::size(colors);
            ball.color = colors[color];
        }

        // Keep a short history of positions and colors, sampled independently of frame rate.
        if (now - lastSample >= sampleInterval)
        {
            std::ranges::rotate(trail, std::prev(std::end(trail)));
            trail.front() = ball;
            lastSample = now;
        }

        window->clear(background);
        float scale = fade;

        for (auto dot : trail)
        {
            dot.radius *= scale;
            dot.color.a = scale;
            window->draw(dot);
            constexpr float falloff = 0.85F;
            scale *= falloff;
        }

        const float offset = ball.radius / 3;
        window->draw(ball);
        window->draw(fungl::Circle{
            .center = {.x = ball.center.x - offset, .y = ball.center.y - offset}, .radius = ball.radius * highlightRatio, .color = highlight});
        return window->display();
    };

    window->handleEvent(
        [&window, &drawBall](const fungl::EventWindow& event) -> std::expected<void, fungl::Error>
        {
            if (event.type == fungl::EventWindow::Type::Closed)
            {
                window->close();
            }
            else if (event.type == fungl::EventWindow::Type::RedrawRequested)
            {
                // The OS can pause the main loop while the user drags the window border.
                return drawBall();
            }

            return {};
        });

    while (window->isOpen())
    {
        if (auto processed = window->processEvents(); !processed)
        {
            std::cerr << processed.error().message << '\n';
            return 1;
        }

        if (!window->isOpen())
        {
            break;
        }

        if (auto drawn = drawBall(); !drawn)
        {
            std::cerr << drawn.error().message << '\n';
            return 1;
        }
    }

    return 0;
}
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
