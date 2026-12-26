#include "Fireworks.h"

Fireworks::Fireworks() : random_{std::random_device{}()}
{
    std::uniform_real_distribution<float> coordinate;
    std::ranges::generate(stars_, [&] { return fungl::Point{.x = coordinate(random_), .y = coordinate(random_)}; });
}

auto Fireworks::update(float seconds, fungl::Size size) -> void
{
    // Keep the size so draw() can place the stars.
    size_ = size;

    for (auto& spark : sparks_)
    {
        spark.age += seconds;
    }

    std::erase_if(sparks_, [](const Spark& spark) { return spark.age >= spark.lifetime; });
    idle_ += seconds;
    constexpr float interval = 0.65F;

    if (std::empty(sparks_))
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
            launch(toPixels(origin), age);
            age -= stagger;
        }
    }
    else if (idle_ >= interval)
    {
        constexpr float left = 0.18F;
        constexpr float right = 0.82F;
        constexpr float top = 0.25F;
        constexpr float bottom = 0.55F;
        std::uniform_real_distribution<float> x{left, right};
        std::uniform_real_distribution<float> y{top, bottom};
        launch(toPixels({.x = x(random_), .y = y(random_)}));
    }
}

auto Fireworks::draw(fungl::DrawList& list) const -> void
{
    constexpr fungl::Color starColor{.r = 0.65F, .g = 0.8F, .b = 1, .a = 0.45F};

    for (const auto star : stars_)
    {
        list.draw(fungl::Circle{.center = toPixels(star), .radius = 1, .color = starColor});
    }

    for (const auto& spark : sparks_)
    {
        list.draw(spark);
    }
}

auto Fireworks::toPixels(fungl::Point point) const -> fungl::Point
{
    return {.x = point.x * static_cast<float>(size_.width), .y = point.y * static_cast<float>(size_.height)};
}

auto Fireworks::launch(fungl::Point origin, float age) -> void
{
    constexpr std::array palette{
        fungl::Color{.r = 1, .g = 0.18F, .b = 0.42F}, fungl::Color{.r = 0.16F, .g = 0.85F, .b = 1}, fungl::Color{.r = 1, .g = 0.65F, .b = 0.12F},
        fungl::Color{.r = 0.72F, .g = 0.35F, .b = 1}, fungl::Color{.r = 0.18F, .g = 1, .b = 0.64F},
    };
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
    const auto color = palette[nextColor_];

    // Make room for the new burst by retiring the oldest sparks first.
    if (std::size(sparks_) + burstSize > maxSparks)
    {
        sparks_.erase(std::begin(sparks_), std::begin(sparks_) + burstSize);
    }

    for (int i = 0; i < burstSize; ++i)
    {
        const float angle = (static_cast<float>(i) + jitter(random_)) * angleStep;
        const float magnitude = speed(random_);
        const fungl::Point velocity{.x = magnitude * std::cos(angle), .y = magnitude * std::sin(angle)};
        sparks_.push_back({.origin = origin, .velocity = velocity, .color = color, .age = age, .lifetime = lifetime(random_)});
    }

    nextColor_ = (nextColor_ + 1) % std::size(palette);
    idle_ = 0;
}
