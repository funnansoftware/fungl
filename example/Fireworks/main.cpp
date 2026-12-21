import std;
import fungl;

#include "Spark.h"

namespace
{
    [[nodiscard]] auto run() -> std::expected<void, fungl::Error>
    {
        auto window = fungl::Window::create();

        if (!window)
        {
            return std::unexpected{std::move(window.error())};
        }

        std::mt19937 generator{std::random_device{}()};
        const auto random = [&generator](float low, float high) { return std::uniform_real_distribution<float>{low, high}(generator); };
        std::array<fungl::Point, 120> stars{};

        for (auto& star : stars)
        {
            star = {random(0, 1), random(0, 1)};
        }

        std::vector<Spark> sparks;
        std::size_t nextColor{};
        float idle{};
        const auto launch = [&](fungl::Point origin, float age = 0.0f)
        {
            constexpr std::array<fungl::Color, 5> palette{{
                {1, 0.18f, 0.42f},
                {0.16f, 0.85f, 1},
                {1, 0.65f, 0.12f},
                {0.72f, 0.35f, 1},
                {0.18f, 1, 0.64f},
            }};
            constexpr int burstSize = 72;
            constexpr int maxSparks = 10 * burstSize;
            const auto color = palette[nextColor++ % std::size(palette)];
            idle = 0;

            // Make room for the new burst by retiring the oldest sparks first.
            if (std::size(sparks) + burstSize > maxSparks)
            {
                sparks.erase(std::begin(sparks), std::begin(sparks) + burstSize);
            }

            for (int i = 0; i < burstSize; ++i)
            {
                const float angle = (i + random(0, 1)) * 2 * std::numbers::pi_v<float> / burstSize;
                const float speed = random(120, 470);
                const fungl::Point velocity{speed * std::cos(angle), speed * std::sin(angle)};
                sparks.push_back({origin, velocity, color, age, random(1.1f, 1.8f)});
            }
        };

        // A touch can also produce a synthetic mouse event, and vice versa.
        window->handleEvent(fungl::Overloaded{
            [&launch](const fungl::EventMouse& mouse)
            {
                if (!mouse.synthetic && mouse.type == fungl::EventMouse::Type::ButtonPressed)
                {
                    launch(mouse.position);
                }
            },
            [&launch](const fungl::EventTouch& touch)
            {
                if (!touch.synthetic && touch.type == fungl::EventTouch::Type::Pressed)
                {
                    launch(touch.position);
                }
            },
        });

        using Clock = std::chrono::steady_clock;
        auto previous = Clock::now();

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

            const float width = static_cast<float>(size->width);
            const float height = static_cast<float>(size->height);
            const auto now = Clock::now();
            const float elapsed = std::min(0.05f, std::chrono::duration<float>{now - previous}.count());
            previous = now;
            idle += elapsed;

            if (std::empty(sparks))
            {
                // Start mid-show with three bursts at different stages of flight.
                launch({0.26f * width, 0.45f * height}, 0.48f);
                launch({0.72f * width, 0.36f * height}, 0.32f);
                launch({0.49f * width, 0.54f * height}, 0.16f);
            }
            else if (idle >= 0.65f)
            {
                launch({random(0.18f, 0.82f) * width, random(0.25f, 0.55f) * height});
            }

            window->clear({0.018f, 0.032f, 0.095f});

            for (const auto star : stars)
            {
                window->draw(fungl::Circle{.center = {star.x * width, star.y * height}, .radius = 1, .color = {0.65f, 0.8f, 1, 0.45f}});
            }

            for (auto& spark : sparks)
            {
                window->draw(spark);
                spark.age += elapsed;
            }

            std::erase_if(sparks, [](const Spark& spark) { return spark.age >= spark.lifetime; });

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
