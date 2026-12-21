import std;
import fungl;

namespace
{
    // Move along one axis and point the velocity back into the window on impact.
    [[nodiscard]] auto bounce(float& position, float& velocity, float radius, int extent, float seconds) -> bool
    {
        const float edge = static_cast<float>(extent) - radius;
        position += velocity * seconds;

        if (position < radius || position > edge)
        {
            velocity = position < radius ? std::abs(velocity) : -std::abs(velocity);
            position = std::clamp(position, radius, edge);
            return true;
        }

        return false;
    }

    [[nodiscard]] auto run() -> std::expected<void, fungl::Error>
    {
        auto window = fungl::Window::create();

        if (!window)
        {
            return std::unexpected{std::move(window.error())};
        }

        constexpr std::array colors{
            fungl::Color{0.18f, 0.94f, 0.82f},
            fungl::Color{1.0f, 0.73f, 0.2f},
            fungl::Color{1.0f, 0.34f, 0.47f},
            fungl::Color{0.65f, 0.5f, 1.0f},
        };
        std::size_t color = 0;
        fungl::Circle ball{.center = {100, 100}, .color = colors[color]};
        fungl::Point velocity{420, 270};
        std::array<fungl::Circle, 10> trail{};
        using Clock = std::chrono::steady_clock;
        auto previous = Clock::now();
        auto lastSample = previous;

        while (window->isOpen())
        {
            if (auto processed = window->processEvents(); !processed)
            {
                return processed;
            }

            if (!window->isOpen())
            {
                break;
            }

            auto size = window->size();

            if (!size)
            {
                return std::unexpected{std::move(size.error())};
            }

            // Cap the time step so a pause during a resize won't send the ball across the window.
            const auto now = Clock::now();
            const float seconds = std::min(0.05f, std::chrono::duration<float>{now - previous}.count());
            previous = now;

            // Leave room to bounce even when the window is very small.
            const float shorterSide = static_cast<float>(std::min(size->width, size->height));
            ball.radius = std::min(40.0f, shorterSide / 4);
            const bool hitX = bounce(ball.center.x, velocity.x, ball.radius, size->width, seconds);
            const bool hitY = bounce(ball.center.y, velocity.y, ball.radius, size->height, seconds);

            if (hitX || hitY)
            {
                color = (color + 1) % std::size(colors);
                ball.color = colors[color];
            }

            // Keep a short history of positions and colors, sampled independently of frame rate.
            if (now - lastSample >= std::chrono::milliseconds{50})
            {
                std::shift_right(std::begin(trail), std::end(trail), 1);
                trail[0] = ball;
                lastSample = now;
            }

            window->clear({0.04f, 0.06f, 0.13f});
            float scale = 0.7f;

            for (auto dot : trail)
            {
                dot.radius *= scale;
                dot.color.a = scale;
                window->draw(dot);
                scale *= 0.85f;
            }

            window->draw(ball);
            const float offset = ball.radius / 3;
            window->draw(
                fungl::Circle{.center = {ball.center.x - offset, ball.center.y - offset}, .radius = ball.radius / 5, .color = {1, 1, 1, 0.8f}});

            if (auto presented = window->display(); !presented)
            {
                return presented;
            }
        }

        return {};
    }
}

auto main() -> int
{
    if (auto result = run(); !result)
    {
        std::cerr << result.error().message << '\n';
        return 1;
    }

    return 0;
}
