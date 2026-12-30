#include "Ship.h"
#include "Artwork.h"
#include "Game.h"

namespace
{
    using namespace std::chrono_literals;

    // Both sprites start as unit squares centered on their own origin.
    constexpr fungl::Size Unit{.width = 1, .height = 1};
    constexpr fungl::Point Center{.x = 0.5F, .y = 0.5F};
    constexpr std::array Exhaust{
        fungl::SpriteFrame{.source = {.x = 0, .y = 48, .width = 8, .height = 8}, .duration = 80ms},
        fungl::SpriteFrame{.source = {.x = 8, .y = 48, .width = 8, .height = 8}, .duration = 80ms},
    };

    [[nodiscard]] auto ValidateHull(fungl::Image image) -> std::expected<fungl::Image, fungl::Error>
    {
        const auto [width, height] = image.size();

        if (width != art::TileSize || height != art::TileSize)
        {
            return std::unexpected{
                fungl::Error{.code = fungl::ErrorCode::InvalidImage, .message = "Use a 16x16 ship PNG exported from Pixel Painter."}};
        }

        if (std::ranges::none_of(image.pixels(), [](fungl::Pixel pixel) { return pixel.a != 0; }))
        {
            return std::unexpected{
                fungl::Error{.code = fungl::ErrorCode::InvalidImage, .message = "The ship is fully transparent. Paint at least one pixel."}};
        }

        return image;
    }

    [[nodiscard]] auto Hull(const fungl::Texture& texture) -> fungl::Sprite
    {
        return fungl::Sprite{.texture = texture, .size = Unit, .origin = Center};
    }
}

Ship::Ship(const fungl::Texture& sheet, fungl::SpriteAnimation animation)
    : exhaust_{.texture = sheet, .size = Unit, .source = animation.source(), .origin = Center}, animation_{std::move(animation)}
{
}

auto Ship::create(const fungl::Texture& sheet) -> std::expected<Ship, fungl::Error>
{
    auto hull = art::Rocket().and_then(ValidateHull).and_then([](const fungl::Image& image) { return fungl::Texture::create(image); });

    if (!hull)
    {
        return std::unexpected{std::move(hull.error())};
    }

    auto animation = fungl::SpriteAnimation::create(Exhaust);

    if (!animation)
    {
        return std::unexpected{std::move(animation.error())};
    }

    // The root moves both sprites. Draw the hull over the base of the flame.
    Ship ship{sheet, std::move(*animation)};
    const auto root = ship.scene_.root();
    auto flame = ship.scene_.add(root, ship.exhaust_);

    if (!flame)
    {
        return std::unexpected{std::move(flame.error())};
    }

    ship.flame_ = *flame;
    auto body = ship.scene_.add(root, Hull(*hull));

    if (!body)
    {
        return std::unexpected{std::move(body.error())};
    }

    ship.hull_ = *body;
    return ship;
}

auto Ship::replaceHull(fungl::assets::Cache& cache, const std::filesystem::path& path, std::span<const std::byte> bytes)
    -> std::expected<void, fungl::Error>
{
    auto image = fungl::Image::create(bytes).and_then(ValidateHull);

    if (!image)
    {
        return std::unexpected{std::move(image.error())};
    }

    // The loader already read this version. Publish its pixels and texture together.
    auto hull = cache.replaceTexture(path, std::move(*image));

    if (!hull)
    {
        return std::unexpected{std::move(hull.error())};
    }

    // Only commit the replacement after validation and upload. The flame stays in phase.
    if (auto changed = scene_.update(hull_, Hull(**hull)); !changed)
    {
        return changed;
    }

    custom_ = true;
    return {};
}

auto Ship::update(const Flight& state, std::chrono::nanoseconds time) -> std::expected<void, fungl::Error>
{
    // Simulation time freezes on pause.
    animation_.advance(time - previousTime_);
    previousTime_ = time;
    const auto frame = animation_.source();

    if (frame != exhaust_.source)
    {
        auto next = exhaust_;
        next.source = frame;

        if (auto changed = scene_.update(flame_, next); !changed)
        {
            return changed;
        }

        exhaust_ = std::move(next);
    }

    constexpr float titleY = 404;
    constexpr float bob = 5;
    constexpr float titleSize = 110;
    constexpr float flightSize = 72;
    const bool ready = state.phase == Flight::Phase::Ready;
    const auto seconds = std::chrono::duration<float>{time}.count();
    const auto center = ready ? fungl::Point{.x = Game::Width / 2, .y = titleY + (bob * std::sin(seconds * 3))} : state.ship;
    const float diameter = ready ? titleSize : flightSize;

    // Keep the flame a whole number of playfield pixels wide at either ship size.
    using fungl::Transform2D;
    constexpr float tailOffset = 0.66F;
    constexpr float flameScale = 0.45F;
    const float length = std::round(diameter * flameScale) / diameter;
    const auto tail = Transform2D::translation({.y = tailOffset}) * Transform2D::scaling(length, length);

    if (auto placed = scene_.setTransform(flame_, tail); !placed)
    {
        return placed;
    }

    const auto pose = Transform2D::translation(center) * Transform2D::rotation(ready ? 0 : state.bank) * Transform2D::scaling(diameter, diameter);
    return scene_.setTransform(scene_.root(), pose);
}

auto Ship::scene() const noexcept -> const fungl::scene::Scene&
{
    return scene_;
}

auto Ship::custom() const noexcept -> bool
{
    return custom_;
}
