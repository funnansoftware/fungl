#pragma once

import std;
import fungl;

#include "../common/PixelLabel.h"
#include "Game.h"
#include "Ship.h"

struct View
{
    fungl::Window& window;
    const fungl::Texture& sky;
    const fungl::Texture& sheet;
    const Ship& ship;
    float time;

    auto draw(const Game& game, fungl::Size size, std::string_view notice) -> void
    {
        scale = std::min(size.width / Game::width, size.height / Game::height);
        origin = {(size.width - Game::width * scale) / 2, (size.height - Game::height * scale) / 2};
        window.clear(ink);
        window.draw(fungl::Sprite{.texture = sky, .position = origin, .size = {pixels(Game::width), pixels(Game::height)}});
        stars();

        if (game.phase == Game::Phase::Ready)
        {
            title(notice);
        }
        else
        {
            flight(game);

            if (game.phase != Game::Phase::Flying)
            {
                const bool paused = game.phase == Game::Phase::Paused;
                const bool won = game.phase == Game::Phase::Delivered;
                panel({640, 360}, 1280, 720, {0.025f, 0.025f, 0.1f, 0.76f});
                label(paused ? "PAUSED" : won ? "CARGO DELIVERED" : "SHIP LOST", 640, 270, 9, won ? mint : white);
                const auto stats = std::to_string(game.cargo) + " CRYSTALS   " + std::to_string(static_cast<int>(game.elapsed)) + " SECONDS";
                label(stats, 640, 358, 3, white);
                prompt(paused ? "RESUME" : "FLY AGAIN", 450);
            }
        }

        // Cover anything that moved beyond the playfield in a non-16:9 window.
        const int x = static_cast<int>(std::ceil(origin.x));
        const int y = static_cast<int>(std::ceil(origin.y));
        window.draw(fungl::Rectangle{.size = {x, size.height}, .color = ink});
        window.draw(fungl::Rectangle{.size = {size.width, y}, .color = ink});
        window.draw(fungl::Rectangle{.position = {size.width - origin.x, 0}, .size = {x, size.height}, .color = ink});
        window.draw(fungl::Rectangle{.position = {0, size.height - origin.y}, .size = {size.width, y}, .color = ink});
    }

    float scale{1};
    fungl::Point origin{};

private:
    static constexpr fungl::Color ink{0.025f, 0.025f, 0.09f};
    static constexpr fungl::Color white{1, 0.98f, 0.93f};
    static constexpr fungl::Color mint{0.4f, 1, 0.86f};
    static constexpr fungl::Color gold{1, 0.78f, 0.31f};
    static constexpr fungl::Color muted{0.75f, 0.73f, 0.94f};

    [[nodiscard]] auto pixels(float length) const -> int
    {
        return static_cast<int>(std::round(length * scale));
    }

    [[nodiscard]] auto point(fungl::Point world) const -> fungl::Point
    {
        return {origin.x + world.x * scale, origin.y + world.y * scale};
    }

    auto panel(fungl::Point center, float width, float height, fungl::Color color) const -> void
    {
        const auto corner = point({center.x - width / 2, center.y - height / 2});
        window.draw(fungl::Rectangle{.position = corner, .size = {pixels(width), pixels(height)}, .color = color});
    }

    auto label(std::string_view text, float x, float y, float height, fungl::Color color) const -> void
    {
        // Round down so whole-pixel glyphs still fit their controls after resizing.
        PixelLabel line{text, point({x, y}), std::max(1, static_cast<int>(height * scale)), color};
        line.position.x -= static_cast<float>(line.width()) / 2;
        line.position.y -= 3.5f * line.scale;
        window.draw(line);
    }

    auto sprite(fungl::TextureRect frame, fungl::Point center, float diameter, float angle = 0) const -> void
    {
        const int length = pixels(diameter);
        const float half = static_cast<float>(length) / 2;
        window.draw(fungl::Sprite{
            .texture = sheet, .position = point(center), .size = {length, length}, .source = frame, .origin = {half, half}, .rotation = angle});
    }

    auto stars() const -> void
    {
        // Replaying one seed keeps the stars in their lanes. Larger stars pass faster.
        std::minstd_rand random{17};

        for (int i = 0; i < 180; ++i)
        {
            const float x = static_cast<float>(random() % 1280);
            const float depth = static_cast<float>(i % 3 + 1);
            const float y = std::fmod(static_cast<float>(random() % 720) + time * 12 * depth, Game::height);
            const fungl::Color tint{0.72f, 0.76f, 1, depth * 0.28f};
            panel({x, y}, depth, depth, tint);

            if (i % 14 == 0)
            {
                panel({x, y}, 10, 2, tint);
                panel({x, y}, 2, 10, tint);
            }
        }
    }

    auto rocket(fungl::Point center, float diameter, float bank) const -> void
    {
        const float radians = bank * std::numbers::pi_v<float> / 180;
        const float tail = diameter * 0.66f;
        const fungl::Point exhaust{center.x - tail * std::sin(radians), center.y + tail * std::cos(radians)};
        sprite(std::fmod(time, 0.16f) < 0.08f ? art::flame : art::longFlame, exhaust, diameter * 0.45f, bank);
        const int length = pixels(diameter);
        const float half = static_cast<float>(length) / 2;
        window.draw(
            fungl::Sprite{.texture = ship.texture, .position = point(center), .size = {length, length}, .origin = {half, half}, .rotation = bank});
    }

    auto prompt(std::string_view action, float y) const -> void
    {
        panel({640, y + 6}, 540, 58, {0.06f, 0.42f, 0.5f});
        panel({640, y}, 540, 58, mint);
        label("SPACE OR SOUTH - " + std::string{action}, 640, y, 3, ink);
    }

    auto title(std::string_view notice) const -> void
    {
        sprite(art::meteor, {1100, 159}, 116, time * 15);
        sprite(art::meteor, {1010, 251}, 48, -time * 24);
        sprite(art::meteor, {225, 553}, 90, time * 18);
        sprite(art::meteor, {126, 472}, 36, -time * 12);
        sprite(art::crystal, {400, 400 + 8 * std::sin(time * 2)}, 60);
        sprite(art::crystal, {880, 400 - 8 * std::sin(time * 2)}, 60);
        label("METEOR", 640, 112, 13, {0.34f, 0.25f, 0.62f});
        label("METEOR", 640, 102, 13, white);
        label("COURIER", 640, 228, 13, {0.75f, 0.21f, 0.35f});
        label("COURIER", 640, 218, 13, gold);
        label("COLLECT 5 CRYSTALS AND REACH THE GATE", 640, 307, 3, mint);
        rocket({640, 404 + 5 * std::sin(time * 3)}, 110, 0);
        prompt("LAUNCH", 555);
        label("WASD OR ARROWS    LEFT STICK OR D-PAD    P OR START TO PAUSE", 640, 628, 2, white);
        label(notice, 640, 675, 2, ship.custom ? mint : muted);
    }

    auto flight(const Game& game) const -> void
    {
        if (game.cargo == Game::capacity)
        {
            window.draw(fungl::Circle{.center = point(Game::gate),
                                      .radius = scale * (57 + 4 * std::sin(time * 5)),
                                      .color = {0.14f, 0.96f, 0.85f, 0.14f},
                                      .outline = {mint, 4 * scale}});
            label("DOCK", 640, 160, 3, mint);
        }

        for (const auto& body : game.bodies)
        {
            if (body.crystal)
            {
                window.draw(fungl::Circle{.center = point(body.position), .radius = scale * 34, .color = {0.14f, 0.96f, 0.85f, 0.12f}});
            }

            sprite(body.crystal ? art::crystal : art::meteor, body.position, body.radius * 2.3f, body.spin * game.elapsed);
        }

        if (game.shield > 0 || game.flash > 0)
        {
            const auto color = game.shield > 0 ? gold : mint;
            window.draw(fungl::Circle{
                .center = point(game.ship), .radius = scale * 49, .color = {color.r, color.g, color.b, 0.15f}, .outline = {color, 3 * scale}});
        }

        rocket(game.ship, 72, game.bank);
        panel({640, 36}, 1280, 72, ink);
        label("HULL", 73, 36, 3, white);

        for (int i = 0; i < game.hull; ++i)
        {
            sprite(art::heart, {148.0f + 42 * i, 36}, 36);
        }

        label(game.cargo == Game::capacity ? "FLY TO THE GATE" : "COLLECT CRYSTALS", 640, 36, 3, mint);
        sprite(art::crystal, {980, 36}, 40);
        label("CARGO " + std::to_string(game.cargo) + " OF " + std::to_string(Game::capacity), 1125, 36, 3, white);
    }
};
