#include "View.h"

#include "Game.h"
#include "Ship.h"

namespace
{
    constexpr fungl::Color Ink{.r = 0.025F, .g = 0.025F, .b = 0.09F};
    constexpr fungl::Color White{.r = 1, .g = 0.98F, .b = 0.93F};
    constexpr fungl::Color Mint{.r = 0.4F, .g = 1, .b = 0.86F};
    constexpr fungl::Color Gold{.r = 1, .g = 0.78F, .b = 0.31F};
    constexpr fungl::Color Muted{.r = 0.75F, .g = 0.73F, .b = 0.94F};
    constexpr float CenterX = Game::Width / 2;
    constexpr fungl::TextureRect Meteor{.x = 0, .y = 0, .width = 16, .height = 16};
    constexpr fungl::TextureRect Crystal{.x = 0, .y = 16, .width = 16, .height = 16};
    constexpr fungl::TextureRect Heart{.x = 0, .y = 32, .width = 16, .height = 16};
    constexpr fungl::TextureRect Flame{.x = 0, .y = 48, .width = 8, .height = 8};
    constexpr fungl::TextureRect LongFlame{.x = 8, .y = 48, .width = 8, .height = 8};
}

View::View(fungl::Window& window, const fungl::Texture& sky, const Ship& ship, const fungl::Texture& sheet)
    : window_{window}, sky_{sky}, ship_{ship}, sheet_{sheet}
{
    meteor_.text = "METEOR";
    courier_.text = "COURIER";
    instructions_.text = "COLLECT 5 CRYSTALS AND REACH THE GATE";
    controls_.text = "WASD OR ARROWS    LEFT STICK OR D-PAD    P OR START TO PAUSE";
    dock_.text = "DOCK";
    hull_.text = "HULL";
}

auto View::draw(const Flight& state, fungl::Size size, float time, std::string_view notice) -> void
{
    time_ = time;
    const auto width = static_cast<float>(size.width);
    const auto height = static_cast<float>(size.height);
    scale_ = std::min(width / Game::Width, height / Game::Height);
    origin_ = {.x = (width - (Game::Width * scale_)) / 2, .y = (height - (Game::Height * scale_)) / 2};
    window_.clear(Ink);
    window_.draw(fungl::Sprite{.texture = sky_, .position = origin_, .size = {.width = pixels(Game::Width), .height = pixels(Game::Height)}});
    stars();

    if (state.phase == Flight::Phase::Ready)
    {
        title(notice);
    }
    else
    {
        flight(state);

        if (state.phase != Flight::Phase::Flying)
        {
            result(state);
        }
    }

    // Cover anything that moved beyond the playfield in a non-16:9 window.
    const fungl::Size side{.width = static_cast<int>(std::ceil(origin_.x)), .height = size.height};
    const fungl::Size bar{.width = size.width, .height = static_cast<int>(std::ceil(origin_.y))};
    window_.draw(fungl::Rectangle{.size = side, .color = Ink});
    window_.draw(fungl::Rectangle{.size = bar, .color = Ink});
    window_.draw(fungl::Rectangle{.position = {.x = width - origin_.x}, .size = side, .color = Ink});
    window_.draw(fungl::Rectangle{.position = {.y = height - origin_.y}, .size = bar, .color = Ink});
}

auto View::pixels(float length) const -> int
{
    return static_cast<int>(std::round(length * scale_));
}

auto View::point(fungl::Point world) const -> fungl::Point
{
    return {.x = origin_.x + (world.x * scale_), .y = origin_.y + (world.y * scale_)};
}

auto View::panel(fungl::Point center, float width, float height, fungl::Color color) const -> void
{
    const auto corner = point({.x = center.x - (width / 2), .y = center.y - (height / 2)});
    window_.draw(fungl::Rectangle{.position = corner, .size = {.width = pixels(width), .height = pixels(height)}, .color = color});
}

auto View::label(fungl::Text& line, fungl::Point center, float height, fungl::Color color) const -> void
{
    // Round down so whole-pixel glyphs still fit their controls after resizing.
    line.scale = std::max(1, static_cast<int>(height * scale_));
    line.color = color;
    line.position = point(center);

    if (const auto size = line.size())
    {
        line.position.x -= static_cast<float>(size->width) / 2;
        line.position.y -= static_cast<float>(size->height) / 2;
    }

    // Always draw so display() can report a text preparation failure.
    window_.draw(line);
}

auto View::sprite(fungl::TextureRect frame, float diameter, fungl::Point center, float angle) const -> void
{
    const int length = pixels(diameter);
    const float half = static_cast<float>(length) / 2;
    window_.draw(fungl::Sprite{.texture = sheet_,
                               .position = point(center),
                               .size = {.width = length, .height = length},
                               .source = frame,
                               .origin = {.x = half, .y = half},
                               .rotation = angle});
}

auto View::stars() const -> void
{
    // Replaying one seed keeps the stars in their lanes. Larger stars pass faster.
    constexpr unsigned int seed = 17;
    constexpr int starCount = 180;
    constexpr int sparkleInterval = 14;
    constexpr float sparkleWidth = 10;
    constexpr float speed = 12;
    constexpr float opacity = 0.28F;
    constexpr fungl::Color starColor{.r = 0.72F, .g = 0.76F, .b = 1};
    // NOLINTNEXTLINE(bugprone-random-generator-seed,cert-msc32-c,cert-msc51-cpp)
    std::minstd_rand random{seed};

    for (int i = 0; i < starCount; ++i)
    {
        const auto x = static_cast<float>(random() % static_cast<unsigned int>(Game::Width));
        const auto depth = static_cast<float>((i % 3) + 1);
        const auto initialY = static_cast<float>(random() % static_cast<unsigned int>(Game::Height));
        const float y = std::fmod(initialY + (time_ * speed * depth), Game::Height);
        auto tint = starColor;
        tint.a = depth * opacity;
        panel({.x = x, .y = y}, depth, depth, tint);

        if (i % sparkleInterval == 0)
        {
            panel({.x = x, .y = y}, sparkleWidth, 2, tint);
            panel({.x = x, .y = y}, 2, sparkleWidth, tint);
        }
    }
}

auto View::rocket(fungl::Point center, float diameter, float bank) const -> void
{
    constexpr float halfTurn = 180;
    constexpr float tailOffset = 0.66F;
    constexpr float flameScale = 0.45F;
    constexpr float frameTime = 0.08F;
    const float radians = bank * std::numbers::pi_v<float> / halfTurn;
    const float tail = diameter * tailOffset;
    const fungl::Point exhaust{.x = center.x - (tail * std::sin(radians)), .y = center.y + (tail * std::cos(radians))};
    sprite(std::fmod(time_, 2 * frameTime) < frameTime ? Flame : LongFlame, diameter * flameScale, exhaust, bank);
    const int length = pixels(diameter);
    const float half = static_cast<float>(length) / 2;
    window_.draw(fungl::Sprite{.texture = ship_.texture,
                               .position = point(center),
                               .size = {.width = length, .height = length},
                               .origin = {.x = half, .y = half},
                               .rotation = bank});
}

auto View::prompt(std::string_view action, float y) -> void
{
    constexpr float width = 540;
    constexpr float height = 58;
    constexpr float shadow = 6;
    constexpr fungl::Color shade{.r = 0.06F, .g = 0.42F, .b = 0.5F};
    panel({.x = CenterX, .y = y + shadow}, width, height, shade);
    panel({.x = CenterX, .y = y}, width, height, Mint);
    prompt_.text = "SPACE OR SOUTH - ";
    prompt_.text += action;
    label(prompt_, {.x = CenterX, .y = y}, 3, Ink);
}

auto View::title(std::string_view notice) -> void
{
    constexpr std::array meteors{
        Body{.position = {.x = 1100, .y = 159}, .radius = 58, .spin = 15},
        Body{.position = {.x = 1010, .y = 251}, .radius = 24, .spin = -24},
        Body{.position = {.x = 225, .y = 553}, .radius = 45, .spin = 18},
        Body{.position = {.x = 126, .y = 472}, .radius = 18, .spin = -12},
    };

    for (const auto& meteor : meteors)
    {
        sprite(Meteor, 2 * meteor.radius, meteor.position, time_ * meteor.spin);
    }

    constexpr float crystalOffset = 240;
    constexpr float crystalY = 400;
    constexpr float crystalSize = 60;
    constexpr float bob = 8;
    const float offset = bob * std::sin(time_ * 2);
    sprite(Crystal, crystalSize, {.x = CenterX - crystalOffset, .y = crystalY + offset});
    sprite(Crystal, crystalSize, {.x = CenterX + crystalOffset, .y = crystalY - offset});

    constexpr float titleScale = 13;
    constexpr float shadow = 10;
    constexpr float meteorY = 102;
    constexpr float courierY = 218;
    constexpr fungl::Color purple{.r = 0.34F, .g = 0.25F, .b = 0.62F};
    constexpr fungl::Color red{.r = 0.75F, .g = 0.21F, .b = 0.35F};
    label(meteor_, {.x = CenterX, .y = meteorY + shadow}, titleScale, purple);
    label(meteor_, {.x = CenterX, .y = meteorY}, titleScale, White);
    label(courier_, {.x = CenterX, .y = courierY + shadow}, titleScale, red);
    label(courier_, {.x = CenterX, .y = courierY}, titleScale, Gold);

    constexpr fungl::Point instructions{.x = CenterX, .y = 307};
    constexpr float rocketY = 404;
    constexpr float rocketBob = 5;
    constexpr float rocketSize = 110;
    constexpr float launchY = 555;
    constexpr fungl::Point controls{.x = CenterX, .y = 628};
    constexpr fungl::Point status{.x = CenterX, .y = 675};
    label(instructions_, instructions, 3, Mint);
    rocket({.x = CenterX, .y = rocketY + (rocketBob * std::sin(time_ * 3))}, rocketSize, 0);
    prompt("LAUNCH", launchY);
    label(controls_, controls, 2, White);
    notice_.text = notice;
    label(notice_, status, 2, ship_.custom ? Mint : Muted);
}

auto View::flight(const Flight& state) -> void
{
    if (state.cargo == Game::Capacity)
    {
        constexpr float ringRadius = 57;
        constexpr float pulseSpeed = 5;
        constexpr fungl::Color glow{.r = 0.14F, .g = 0.96F, .b = 0.85F, .a = 0.14F};
        window_.draw(fungl::Circle{.center = point(Game::Gate),
                                   .radius = scale_ * (ringRadius + (4 * std::sin(time_ * pulseSpeed))),
                                   .color = glow,
                                   .outline = {.color = Mint, .thickness = 4 * scale_}});
        label(dock_, Game::Gate, 3, Mint);
    }

    for (const auto& body : state.bodies)
    {
        if (body.crystal)
        {
            constexpr float radius = 34;
            constexpr fungl::Color glow{.r = 0.14F, .g = 0.96F, .b = 0.85F, .a = 0.12F};
            window_.draw(fungl::Circle{.center = point(body.position), .radius = scale_ * radius, .color = glow});
        }

        constexpr float spriteSize = 2.3F;
        sprite(body.crystal ? Crystal : Meteor, body.radius * spriteSize, body.position, body.spin * state.elapsed);
    }

    if (state.shield > 0 || state.flash > 0)
    {
        constexpr float radius = 49;
        constexpr float opacity = 0.15F;
        const auto color = state.shield > 0 ? Gold : Mint;
        window_.draw(fungl::Circle{.center = point(state.ship),
                                   .radius = scale_ * radius,
                                   .color = {.r = color.r, .g = color.g, .b = color.b, .a = opacity},
                                   .outline = {.color = color, .thickness = 3 * scale_}});
    }

    constexpr float shipSize = 72;
    constexpr float statusHeight = 72;
    constexpr float y = statusHeight / 2;
    constexpr float hullX = 73;
    constexpr float firstHeart = 148;
    constexpr float spacing = 42;
    constexpr float crystalX = 980;
    constexpr float crystalSize = 40;
    constexpr float cargoX = 1125;
    rocket(state.ship, shipSize, state.bank);
    panel({.x = CenterX, .y = y}, Game::Width, statusHeight, Ink);
    label(hull_, {.x = hullX, .y = y}, 3, White);

    for (int i = 0; i < state.hull; ++i)
    {
        sprite(Heart, statusHeight / 2, {.x = firstHeart + (spacing * static_cast<float>(i)), .y = y});
    }

    objective_.text = state.cargo == Game::Capacity ? "FLY TO THE GATE" : "COLLECT CRYSTALS";
    label(objective_, {.x = CenterX, .y = y}, 3, Mint);
    sprite(Crystal, crystalSize, {.x = crystalX, .y = y});
    cargo_.text = "CARGO " + std::to_string(state.cargo) + " OF " + std::to_string(Game::Capacity);
    label(cargo_, {.x = cargoX, .y = y}, 3, White);
}

auto View::result(const Flight& state) -> void
{
    constexpr fungl::Color shade{.r = 0.025F, .g = 0.025F, .b = 0.1F, .a = 0.76F};
    constexpr fungl::Point heading{.x = CenterX, .y = 270};
    constexpr float headingScale = 9;
    constexpr fungl::Point score{.x = CenterX, .y = 358};
    constexpr float promptY = 450;
    const bool paused = state.phase == Flight::Phase::Paused;
    const bool won = state.phase == Flight::Phase::Delivered;
    panel({.x = CenterX, .y = Game::Height / 2}, Game::Width, Game::Height, shade);
    const std::string_view outcome = won ? "CARGO DELIVERED" : "SHIP LOST";
    heading_.text = paused ? "PAUSED" : outcome;
    label(heading_, heading, headingScale, won ? Mint : White);
    score_.text = std::to_string(state.cargo) + " CRYSTALS   " + std::to_string(static_cast<int>(state.elapsed)) + " SECONDS";
    label(score_, score, 3, White);
    prompt(paused ? "RESUME" : "FLY AGAIN", promptY);
}
