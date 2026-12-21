#pragma once

import std;
import fungl;

#include "Body.h"

// Keep movement and collisions in a fixed playfield, independent of the window size.
struct Game
{
    enum class Phase
    {
        Ready,
        Flying,
        Paused,
        Delivered,
        Wrecked
    };

    static constexpr float width = 1280;
    static constexpr float height = 720;
    static constexpr fungl::Point gate{width / 2, 160};
    static constexpr int capacity = 5;

    Phase phase{Phase::Ready};
    fungl::Point ship{width / 2, 564};
    float bank{};
    int hull{3};
    int cargo{};
    float elapsed{};
    float shield{};
    float flash{};
    std::vector<Body> bodies{
        {{200, 270}, 43, 135, -40},
        {{590, 230}, 22, 125, 0, true},
        {{885, 370}, 36, 150, 72},
        {{1110, 130}, 51, 105, -25},
    };

    auto start() -> void
    {
        if (phase == Phase::Delivered || phase == Phase::Wrecked)
        {
            *this = Game{};
        }

        phase = Phase::Flying;
    }

    auto pause() -> void
    {
        if (phase == Phase::Flying)
        {
            phase = Phase::Paused;
        }
        else if (phase == Phase::Paused)
        {
            phase = Phase::Flying;
        }
    }

    auto update(float seconds, fungl::Point direction) -> void
    {
        if (phase != Phase::Flying)
        {
            return;
        }

        elapsed += seconds;
        shield = std::max(0.0f, shield - seconds);
        flash = std::max(0.0f, flash - seconds);
        constexpr float speed = 400;
        ship.x = std::clamp(ship.x + direction.x * speed * seconds, 42.0f, width - 42);
        ship.y = std::clamp(ship.y + direction.y * speed * seconds, 116.0f, height - 54);
        bank = std::lerp(bank, 18 * direction.x, std::min(1.0f, 10 * seconds));
        spawn(seconds);

        for (auto& body : bodies)
        {
            body.position.y += body.speed * seconds;
        }

        // Remove collected crystals and the meteor that hit us. The short shield
        // prevents a cluster of meteors from taking all three lives at once.
        std::erase_if(bodies,
                      [&](const Body& body)
                      {
                          if (body.position.y - body.radius > height || (body.crystal && cargo == capacity))
                          {
                              return true;
                          }

                          constexpr float shipRadius = 20;

                          if (distance(ship, body.position) >= shipRadius + body.radius || !hull)
                          {
                              return false;
                          }

                          if (body.crystal)
                          {
                              ++cargo;
                              flash = 0.35f;
                              return true;
                          }

                          if (shield > 0)
                          {
                              return false;
                          }

                          --hull;
                          shield = 1.6f;
                          return true;
                      });

        if (hull == 0)
        {
            phase = Phase::Wrecked;
        }
        else if (cargo == capacity && distance(ship, gate) < 52)
        {
            phase = Phase::Delivered;
        }
    }

private:
    std::minstd_rand random{42};
    float nextMeteor{};
    float nextCrystal{0.8f};

    [[nodiscard]] static auto distance(fungl::Point a, fungl::Point b) -> float
    {
        return std::hypot(a.x - b.x, a.y - b.y);
    }

    auto spawn(float seconds) -> void
    {
        const auto range = [&](float low, float high) { return std::uniform_real_distribution<float>{low, high}(random); };
        nextCrystal -= seconds;
        nextMeteor -= seconds;

        if (nextCrystal <= 0 && cargo < capacity)
        {
            bodies.push_back({{range(100, width - 100), -30}, 22, 135, 0, true});
            nextCrystal = 1.6f;
        }

        if (nextMeteor <= 0)
        {
            const fungl::Point entry{range(60, width - 60), -60};
            const auto nearby = [&](const Body& body) { return distance(body.position, entry) < 140; };

            if (std::ranges::none_of(bodies, nearby))
            {
                bodies.push_back({entry, range(26, 50), range(155, 250) + 12 * cargo, range(-85, 85)});
            }

            nextMeteor = 0.43f - 0.035f * cargo;
        }
    }
};
