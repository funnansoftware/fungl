#include "Game.h"

namespace
{
    constexpr unsigned int Seed = 42;
    constexpr float CrystalDelay = 1.6F;
    constexpr float CrystalRadius = 22;

    [[nodiscard]] auto Distance(fungl::Point a, fungl::Point b) -> float
    {
        return std::hypot(a.x - b.x, a.y - b.y);
    }
}

// Use the same obstacle course on each attempt.
// NOLINTNEXTLINE(bugprone-random-generator-seed,cert-msc32-c,cert-msc51-cpp)
Game::Game() : random_{Seed}, nextCrystal_{CrystalDelay / 2}
{
    constexpr fungl::Point startPosition{.x = Width / 2, .y = 564};
    constexpr std::array startingBodies{
        Body{.position = {.x = 200, .y = 270}, .radius = 43, .speed = 135, .spin = -40},
        Body{.position = {.x = 590, .y = 230}, .radius = CrystalRadius, .speed = 125, .crystal = true},
        Body{.position = {.x = 885, .y = 370}, .radius = 36, .speed = 150, .spin = 72},
        Body{.position = {.x = 1110, .y = 130}, .radius = 51, .speed = 105, .spin = -25},
    };
    flight_.ship = startPosition;
    flight_.bodies.assign(std::begin(startingBodies), std::end(startingBodies));
}

auto Game::state() const noexcept -> const Flight&
{
    return flight_;
}

auto Game::start() -> void
{
    if (flight_.phase == Flight::Phase::Delivered || flight_.phase == Flight::Phase::Wrecked)
    {
        *this = Game{};
    }

    flight_.phase = Flight::Phase::Flying;
}

auto Game::pause() -> void
{
    if (flight_.phase == Flight::Phase::Flying)
    {
        flight_.phase = Flight::Phase::Paused;
    }
    else if (flight_.phase == Flight::Phase::Paused)
    {
        flight_.phase = Flight::Phase::Flying;
    }
}

auto Game::update(float seconds, fungl::Point direction) -> FlightEvents
{
    if (flight_.phase != Flight::Phase::Flying)
    {
        return {};
    }

    flight_.elapsed += seconds;
    flight_.shield = std::max(0.0F, flight_.shield - seconds);
    flight_.flash = std::max(0.0F, flight_.flash - seconds);
    constexpr float speed = 400;
    constexpr float sideMargin = 42;
    constexpr float topMargin = 116;
    constexpr float bottomMargin = 54;
    constexpr float maxBank = 18;
    constexpr float turnRate = 10;
    auto& ship = flight_.ship;
    ship.x = std::clamp(ship.x + (direction.x * speed * seconds), sideMargin, Width - sideMargin);
    ship.y = std::clamp(ship.y + (direction.y * speed * seconds), topMargin, Height - bottomMargin);
    flight_.bank = std::lerp(flight_.bank, maxBank * direction.x, std::min(1.0F, turnRate * seconds));
    spawn(seconds);

    for (auto& body : flight_.bodies)
    {
        body.position.y += body.speed * seconds;
    }

    const int cargo = flight_.cargo;
    const int hull = flight_.hull;
    std::erase_if(flight_.bodies, [this](const Body& body) { return remove(body); });
    constexpr float gateRadius = 52;

    if (flight_.hull == 0)
    {
        flight_.phase = Flight::Phase::Wrecked;
    }
    else if (flight_.cargo == Capacity && Distance(ship, Gate) < gateRadius)
    {
        flight_.phase = Flight::Phase::Delivered;
    }

    return {.pickups = flight_.cargo - cargo, .hit = flight_.hull < hull};
}

// Remove collected crystals and the meteor that hit us. The short shield
// prevents a cluster of meteors from taking all three lives at once.
auto Game::remove(const Body& body) -> bool
{
    if (body.position.y - body.radius > Height || (body.crystal && flight_.cargo == Capacity))
    {
        return true;
    }

    constexpr float shipRadius = 20;

    if (Distance(flight_.ship, body.position) >= shipRadius + body.radius || flight_.hull == 0)
    {
        return false;
    }

    if (body.crystal)
    {
        constexpr float flashDuration = 0.35F;
        ++flight_.cargo;
        flight_.flash = flashDuration;
        return true;
    }

    if (flight_.shield > 0)
    {
        return false;
    }

    constexpr float shieldDuration = 1.6F;
    --flight_.hull;
    flight_.shield = shieldDuration;
    return true;
}

auto Game::spawn(float seconds) -> void
{
    const auto range = [this](float low, float high) { return std::uniform_real_distribution<float>{low, high}(random_); };
    nextCrystal_ -= seconds;
    nextMeteor_ -= seconds;

    if (nextCrystal_ <= 0 && flight_.cargo < Capacity)
    {
        constexpr float margin = 100;
        constexpr float top = -30;
        constexpr float speed = 135;
        const fungl::Point entry{.x = range(margin, Width - margin), .y = top};
        flight_.bodies.push_back({.position = entry, .radius = CrystalRadius, .speed = speed, .crystal = true});
        nextCrystal_ = CrystalDelay;
    }

    if (nextMeteor_ <= 0)
    {
        constexpr float margin = 60;
        constexpr float clearance = 140;
        const fungl::Point entry{.x = range(margin, Width - margin), .y = -margin};
        const auto nearby = [entry](const Body& body) { return Distance(body.position, entry) < clearance; };
        const auto cargo = static_cast<float>(flight_.cargo);

        if (std::ranges::none_of(flight_.bodies, nearby))
        {
            constexpr float minRadius = 26;
            constexpr float maxRadius = 50;
            constexpr float minSpeed = 155;
            constexpr float maxSpeed = 250;
            constexpr float speedPerCrystal = 12;
            constexpr float maxSpin = 85;
            flight_.bodies.push_back({.position = entry,
                                      .radius = range(minRadius, maxRadius),
                                      .speed = range(minSpeed, maxSpeed) + (speedPerCrystal * cargo),
                                      .spin = range(-maxSpin, maxSpin)});
        }

        constexpr float initialDelay = 0.43F;
        constexpr float reductionPerCrystal = 0.035F;
        nextMeteor_ = initialDelay - (reductionPerCrystal * cargo);
    }
}
