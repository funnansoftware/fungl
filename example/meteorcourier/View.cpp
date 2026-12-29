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

    [[nodiscard]] auto Panel(fungl::Point center, fungl::Size size, fungl::Color color) -> fungl::Rectangle
    {
        const fungl::Point corner{.x = center.x - (static_cast<float>(size.width) / 2), .y = center.y - (static_cast<float>(size.height) / 2)};
        return {.position = corner, .size = size, .color = color};
    }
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

    // Group the stars by speed so each layer scrolls as a single drawing.
    constexpr unsigned int seed = 17;
    constexpr std::size_t starCount = 180;
    constexpr std::size_t sparkleInterval = 14;
    constexpr int sparkleWidth = 10;
    constexpr float opacity = 0.28F;
    // NOLINTNEXTLINE(bugprone-random-generator-seed,cert-msc32-c,cert-msc51-cpp)
    std::minstd_rand random{seed};

    for (std::size_t i = 0; i < starCount; ++i)
    {
        const auto layer = i % std::size(stars_);
        const auto depth = static_cast<int>(layer + 1);
        const fungl::Point center{.x = static_cast<float>(random() % Game::Playfield.width),
                                  .y = static_cast<float>(random() % Game::Playfield.height)};
        const fungl::Color tint{.r = 0.72F, .g = 0.76F, .b = 1, .a = static_cast<float>(depth) * opacity};
        auto& stars = stars_[layer];
        std::ignore = stars.add(Panel(center, {.width = depth, .height = depth}, tint));

        if (i % sparkleInterval == 0)
        {
            std::ignore = stars.add(Panel(center, {.width = sparkleWidth, .height = 2}, tint));
            std::ignore = stars.add(Panel(center, {.width = 2, .height = sparkleWidth}, tint));
        }
    }
}

auto View::draw(const Flight& state, float time, std::string_view notice) -> void
{
    time_ = time;
    notice_.text = notice;

    // The window fits and clips the entire playfield, leaving the margins clear.
    window_.clear(Ink);
    window_.draw(fungl::Sprite{.texture = sky_, .size = Game::Playfield});
    stars();

    if (state.phase == Flight::Phase::Ready)
    {
        title();
    }
    else
    {
        flight(state);

        if (state.phase != Flight::Phase::Flying)
        {
            result(state);
        }
    }
}

auto View::label(fungl::Text& line, fungl::Point center, int scale, fungl::Color color) const -> void
{
    line.scale = scale;
    line.color = color;
    line.position = center;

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
    const int length = static_cast<int>(std::round(diameter));
    const float half = static_cast<float>(length) / 2;
    window_.draw(fungl::Sprite{.texture = sheet_,
                               .position = center,
                               .size = {.width = length, .height = length},
                               .source = frame,
                               .origin = {.x = half, .y = half},
                               .rotation = angle});
}

auto View::stars() const -> void
{
    constexpr float speed = 12;

    for (auto&& [depth, layer] : std::views::zip(std::views::iota(1), stars_))
    {
        // Scroll both copies with one camera. The upper copy fills the gap as the lower one leaves the screen.
        const float scroll = std::fmod(time_ * speed * static_cast<float>(depth), Game::Height);
        const fungl::Point eye{.x = CenterX, .y = (Game::Height / 2) - scroll};
        const fungl::RenderScope camera{window_, {.camera = fungl::Camera{.position = eye}}};
        window_.draw(layer);
        window_.draw(layer, {.transform = fungl::Transform2D::translation({.y = -Game::Height})});
    }
}

auto View::prompt(std::string_view action, float y) -> void
{
    constexpr fungl::Size size{.width = 540, .height = 58};
    constexpr float shadow = 6;
    constexpr fungl::Color shade{.r = 0.06F, .g = 0.42F, .b = 0.5F};
    window_.draw(Panel({.x = CenterX, .y = y + shadow}, size, shade));
    window_.draw(Panel({.x = CenterX, .y = y}, size, Mint));
    prompt_.text = "SPACE OR SOUTH - ";
    prompt_.text += action;
    label(prompt_, {.x = CenterX, .y = y}, 3, Ink);
}

auto View::title() -> void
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

    constexpr int titleScale = 13;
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
    constexpr float launchY = 555;
    constexpr fungl::Point controls{.x = CenterX, .y = 628};
    constexpr fungl::Point status{.x = CenterX, .y = 675};
    label(instructions_, instructions, 3, Mint);
    window_.draw(ship_.scene());
    prompt("LAUNCH", launchY);
    label(controls_, controls, 2, White);
    label(notice_, status, 2, ship_.custom() ? Mint : Muted);
}

auto View::flight(const Flight& state) -> void
{
    if (state.cargo == Game::Capacity)
    {
        constexpr float ringRadius = 57;
        constexpr float pulseSpeed = 5;
        constexpr fungl::Color glow{.r = 0.14F, .g = 0.96F, .b = 0.85F, .a = 0.14F};
        window_.draw(fungl::Circle{.center = Game::Gate,
                                   .radius = ringRadius + (4 * std::sin(time_ * pulseSpeed)),
                                   .color = glow,
                                   .outline = {.color = Mint, .thickness = 4}});
        label(dock_, Game::Gate, 3, Mint);
    }

    for (const auto& body : state.bodies)
    {
        if (body.crystal)
        {
            constexpr float radius = 34;
            constexpr fungl::Color glow{.r = 0.14F, .g = 0.96F, .b = 0.85F, .a = 0.12F};
            window_.draw(fungl::Circle{.center = body.position, .radius = radius, .color = glow});
        }

        constexpr float spriteSize = 2.3F;
        sprite(body.crystal ? Crystal : Meteor, body.radius * spriteSize, body.position, body.spin * state.elapsed);
    }

    if (state.shield > 0 || state.flash > 0)
    {
        constexpr float radius = 49;
        constexpr float opacity = 0.15F;
        const auto color = state.shield > 0 ? Gold : Mint;
        window_.draw(fungl::Circle{.center = state.ship,
                                   .radius = radius,
                                   .color = {.r = color.r, .g = color.g, .b = color.b, .a = opacity},
                                   .outline = {.color = color, .thickness = 3}});
    }

    constexpr int statusHeight = 72;
    constexpr float y = static_cast<float>(statusHeight) / 2;
    constexpr float hullX = 73;
    constexpr float firstHeart = 148;
    constexpr float spacing = 42;
    constexpr float crystalX = 980;
    constexpr float crystalSize = 40;
    constexpr float cargoX = 1125;
    window_.draw(ship_.scene());
    window_.draw(fungl::Rectangle{.size = {.width = Game::Playfield.width, .height = statusHeight}, .color = Ink});
    label(hull_, {.x = hullX, .y = y}, 3, White);

    for (int i = 0; i < state.hull; ++i)
    {
        sprite(Heart, static_cast<float>(statusHeight) / 2, {.x = firstHeart + (spacing * static_cast<float>(i)), .y = y});
    }

    objective_.text = state.cargo == Game::Capacity ? "FLY TO THE GATE" : "COLLECT CRYSTALS";
    constexpr float objectiveY = 23;
    constexpr float audioY = 53;
    label(objective_, {.x = CenterX, .y = objectiveY}, 3, Mint);
    label(notice_, {.x = CenterX, .y = audioY}, 2, Muted);
    sprite(Crystal, crystalSize, {.x = crystalX, .y = y});
    cargo_.text = "CARGO " + std::to_string(state.cargo) + " OF " + std::to_string(Game::Capacity);
    label(cargo_, {.x = cargoX, .y = y}, 3, White);
}

auto View::result(const Flight& state) -> void
{
    constexpr fungl::Color shade{.r = 0.025F, .g = 0.025F, .b = 0.1F, .a = 0.76F};
    constexpr fungl::Point heading{.x = CenterX, .y = 270};
    constexpr int headingScale = 9;
    constexpr fungl::Point score{.x = CenterX, .y = 358};
    constexpr float promptY = 450;
    const bool paused = state.phase == Flight::Phase::Paused;
    const bool won = state.phase == Flight::Phase::Delivered;
    window_.draw(fungl::Rectangle{.size = Game::Playfield, .color = shade});
    const std::string_view outcome = won ? "CARGO DELIVERED" : "SHIP LOST";
    heading_.text = paused ? "PAUSED" : outcome;
    label(heading_, heading, headingScale, won ? Mint : White);
    score_.text = std::to_string(state.cargo) + " CRYSTALS   " + std::to_string(static_cast<int>(state.elapsed)) + " SECONDS";
    label(score_, score, 3, White);
    prompt(paused ? "RESUME" : "FLY AGAIN", promptY);
}
