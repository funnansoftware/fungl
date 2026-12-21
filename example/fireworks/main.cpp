import std;
import fungl;

#include "Spark.h"

namespace
{
    auto DrawStars(fungl::Window& window, std::span<const fungl::Point> stars, fungl::Size size) -> void
    {
        constexpr fungl::Color starColor{.r = 0.65F, .g = 0.8F, .b = 1, .a = 0.45F};

        for (const auto star : stars)
        {
            const fungl::Point center{.x = star.x * static_cast<float>(size.width), .y = star.y * static_cast<float>(size.height)};
            window.draw(fungl::Circle{.center = center, .radius = 1, .color = starColor});
        }
    }

    auto Burst(std::vector<Spark>& sparks, std::mt19937& generator, fungl::Point origin, fungl::Color color, float age) -> void
    {
        constexpr int burstSize = 72;
        constexpr int maxSparks = 10 * burstSize;
        constexpr float angleStep = 2 * std::numbers::pi_v<float> / burstSize;
        constexpr float minSpeed = 120;
        constexpr float maxSpeed = 470;
        constexpr float shortLife = 1.1F;
        constexpr float longLife = 1.8F;
        std::uniform_real_distribution<float> jitter;
        std::uniform_real_distribution<float> speed{minSpeed, maxSpeed};
        std::uniform_real_distribution<float> lifetime{shortLife, longLife};

        // Make room for the new burst by retiring the oldest sparks first.
        if (std::size(sparks) + burstSize > maxSparks)
        {
            sparks.erase(std::begin(sparks), std::begin(sparks) + burstSize);
        }

        for (int i = 0; i < burstSize; ++i)
        {
            const float angle = (static_cast<float>(i) + jitter(generator)) * angleStep;
            const float magnitude = speed(generator);
            const fungl::Point velocity{.x = magnitude * std::cos(angle), .y = magnitude * std::sin(angle)};
            sparks.push_back({.origin = origin, .velocity = velocity, .color = color, .age = age, .lifetime = lifetime(generator)});
        }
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

    constexpr std::size_t starCount = 120;
    constexpr fungl::Color sky{.r = 0.018F, .g = 0.032F, .b = 0.095F};
    std::mt19937 generator{std::random_device{}()};
    std::uniform_real_distribution<float> coordinate;
    std::array<fungl::Point, starCount> stars{};

    std::ranges::generate(stars, [&] { return fungl::Point{.x = coordinate(generator), .y = coordinate(generator)}; });

    std::vector<Spark> sparks;
    std::size_t nextColor{};
    float idle{};
    const auto launch = [&](fungl::Point origin, float age = 0.0F)
    {
        constexpr std::array palette{
            fungl::Color{.r = 1, .g = 0.18F, .b = 0.42F}, fungl::Color{.r = 0.16F, .g = 0.85F, .b = 1}, fungl::Color{.r = 1, .g = 0.65F, .b = 0.12F},
            fungl::Color{.r = 0.72F, .g = 0.35F, .b = 1}, fungl::Color{.r = 0.18F, .g = 1, .b = 0.64F},
        };
        Burst(sparks, generator, origin, palette.at(nextColor), age);
        nextColor = (nextColor + 1) % std::size(palette);
        idle = 0;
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

    constexpr float interval = 0.65F;
    constexpr float left = 0.18F;
    constexpr float right = 0.82F;
    constexpr float top = 0.25F;
    constexpr float bottom = 0.55F;
    std::uniform_real_distribution<float> x{left, right};
    std::uniform_real_distribution<float> y{top, bottom};
    using Clock = std::chrono::steady_clock;
    auto previous = Clock::now();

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

        auto size = window->size();

        if (!size)
        {
            std::cerr << size.error().message << '\n';
            return 1;
        }

        const auto width = static_cast<float>(size->width);
        const auto height = static_cast<float>(size->height);
        const auto now = Clock::now();
        const float elapsed = std::min(0.05F, std::chrono::duration<float>{now - previous}.count());
        previous = now;
        idle += elapsed;

        if (std::empty(sparks))
        {
            // Start mid-show with three bursts at different stages of flight.
            constexpr std::array opening{
                fungl::Point{.x = 0.26F, .y = 0.45F},
                fungl::Point{.x = 0.72F, .y = 0.36F},
                fungl::Point{.x = 0.49F, .y = 0.54F},
            };
            constexpr float stagger = 0.16F;
            float age = stagger * std::size(opening);

            for (const auto origin : opening)
            {
                launch({.x = origin.x * width, .y = origin.y * height}, age);
                age -= stagger;
            }
        }
        else if (idle >= interval)
        {
            launch({.x = x(generator) * width, .y = y(generator) * height});
        }

        window->clear(sky);
        DrawStars(*window, stars, *size);

        for (auto& spark : sparks)
        {
            window->draw(spark);
            spark.age += elapsed;
        }

        std::erase_if(sparks, [](const Spark& spark) { return spark.age >= spark.lifetime; });

        if (auto presented = window->display(); !presented)
        {
            std::cerr << presented.error().message << '\n';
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
