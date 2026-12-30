#include "Test.h"

#include "../example/meteorcourier/Artwork.h"
#include "../example/meteorcourier/Flight.h"
#include "../example/meteorcourier/Ship.h"

namespace
{
    constexpr fungl::Size TargetSize{.width = 256, .height = 128};
    constexpr fungl::Pixel Cockpit{.r = 54, .g = 223, .b = 255};

    auto CheckShipPixels(const fungl::Image& image, fungl::Pixel flame, fungl::Pixel tip, fungl::Pixel hull) -> void
    {
        // Sample the cockpit and texels (4, 4) and (4, 7) of the 8x8 flame at flight scale.
        constexpr int x = 130;
        constexpr int cockpitY = 50;
        constexpr int flameY = 97;
        constexpr int tipY = 109;
        const auto actualHull = image.getPixel(x, cockpitY);
        const auto actualFlame = image.getPixel(x, flameY);
        const auto actualTip = image.getPixel(x, tipY);
        ASSERT_TRUE(actualHull && actualFlame && actualTip);
        EXPECT_EQ(*actualHull, hull);
        EXPECT_EQ(*actualFlame, flame);
        EXPECT_EQ(*actualTip, tip);
    }

    auto ExpectShip(fungl::RenderTexture& target, Ship& ship, std::chrono::milliseconds time, fungl::Pixel flame, fungl::Pixel tip,
                    fungl::Pixel hull = Cockpit) -> void
    {
        SCOPED_TRACE(std::format("animation time {} ms", time.count()));
        constexpr fungl::Point center{.x = 128, .y = 48};
        const Flight flight{.phase = Flight::Phase::Flying, .ship = center, .bodies = {}};
        const auto updated = ship.update(flight, time);
        ASSERT_TRUE(updated) << updated.error().message;
        target.clear();
        target.draw(ship.scene());
        const auto displayed = target.display();
        ASSERT_TRUE(displayed) << displayed.error().message;
        const auto image = target.capture();
        ASSERT_TRUE(image) << image.error().message;

        CheckShipPixels(*image, flame, tip, hull);

        if (::testing::Test::HasFailure())
        {
            const auto saved = image->savePng(std::format("ship-{}ms.png", time.count()));
            EXPECT_TRUE(saved) << saved.error().message;
        }
    }
}

GPU_TEST(Ship, ExhaustLoopsAndHoldsAtTheSameSimulationTime)
{
    using namespace std::chrono_literals;
    auto target = fungl::RenderTexture::create(TargetSize);
    ASSERT_TRUE(target) << target.error().message;
    const auto sheet = art::SpriteSheet();
    ASSERT_TRUE(sheet) << sheet.error().message;
    auto ship = Ship::create(*sheet);
    ASSERT_TRUE(ship) << ship.error().message;

    constexpr fungl::Pixel orange{.r = 255, .g = 126, .b = 64};
    constexpr fungl::Pixel yellow{.r = 255, .g = 213, .b = 84};
    constexpr fungl::Pixel red{.r = 255, .g = 78, .b = 107};
    constexpr fungl::Pixel black{};
    constexpr auto frame = 80ms;
    ExpectShip(*target, *ship, 0ms, orange, black);
    ExpectShip(*target, *ship, frame - 1ms, orange, black);
    ExpectShip(*target, *ship, frame, yellow, red);
    ExpectShip(*target, *ship, frame, yellow, red);
    ExpectShip(*target, *ship, (2 * frame) - 1ms, yellow, red);
    ExpectShip(*target, *ship, 2 * frame, orange, black);
}

GPU_TEST(Ship, KeepsTheLastGoodHullAndExhaustWhenReloadFails)
{
    using namespace std::chrono_literals;
    auto target = fungl::RenderTexture::create(TargetSize);
    ASSERT_TRUE(target) << target.error().message;
    const auto sheet = art::SpriteSheet();
    ASSERT_TRUE(sheet) << sheet.error().message;
    auto ship = Ship::create(*sheet);
    ASSERT_TRUE(ship) << ship.error().message;

    constexpr auto frame = 80ms;
    constexpr fungl::Pixel yellow{.r = 255, .g = 213, .b = 84};
    constexpr fungl::Pixel red{.r = 255, .g = 78, .b = 107};
    fungl::assets::Cache cache;
    const std::filesystem::path path{"pixel-painter.png"};
    const auto corrupt = ship->replaceHull(cache, path, {});
    ASSERT_FALSE(corrupt);
    EXPECT_EQ(corrupt.error().code, fungl::ErrorCode::ImageLoadFailed);
    EXPECT_FALSE(ship->custom());
    ExpectShip(*target, *ship, frame, yellow, red);

    constexpr fungl::Size size{.width = art::TileSize, .height = art::TileSize};
    constexpr fungl::Pixel green{.g = 255};
    const auto replace = [&](fungl::Size dimensions, fungl::Pixel color)
    {
        return fungl::Image::create(dimensions, color)
            .and_then([](const fungl::Image& image) { return image.encodePng(); })
            .and_then([&](const auto& bytes) { return ship->replaceHull(cache, path, bytes); });
    };
    const auto installed = replace(size, green);
    ASSERT_TRUE(installed) << installed.error().message;
    EXPECT_TRUE(ship->custom());
    ExpectShip(*target, *ship, frame, yellow, red, green);

    // All PNGs come from memory. A cache hit must not need the file on disk.
    const auto original = cache.image(path);
    ASSERT_TRUE(original) << original.error().message;
    const auto texture = cache.texture(path);
    ASSERT_TRUE(texture) << texture.error().message;
    const auto reject = [&](const std::expected<void, fungl::Error>& rejected, fungl::ErrorCode code)
    {
        ASSERT_FALSE(rejected);
        EXPECT_EQ(rejected.error().code, code);
        EXPECT_EQ(cache.image(path), *original);
        EXPECT_EQ(cache.texture(path), *texture);
        EXPECT_TRUE(ship->custom());
        ExpectShip(*target, *ship, frame, yellow, red, green);
    };

    reject(ship->replaceHull(cache, path, {}), fungl::ErrorCode::ImageLoadFailed);
    reject(replace(size, {.a = 0}), fungl::ErrorCode::InvalidImage);
    reject(replace({.width = art::TileSize, .height = 1}, red), fungl::ErrorCode::InvalidImage);

    constexpr fungl::Pixel blue{.b = 255};
    const auto retried = replace(size, blue);
    ASSERT_TRUE(retried) << retried.error().message;
    ExpectShip(*target, *ship, frame, yellow, red, blue);
    const auto current = cache.image(path);
    ASSERT_TRUE(current) << current.error().message;
    EXPECT_NE(*current, *original);
    EXPECT_TRUE(std::ranges::all_of((*original)->pixels(), [=](fungl::Pixel pixel) { return pixel == green; }));
    EXPECT_TRUE(std::ranges::all_of((*current)->pixels(), [=](fungl::Pixel pixel) { return pixel == blue; }));
    const auto updated = cache.texture(path);
    ASSERT_TRUE(updated) << updated.error().message;
    EXPECT_NE(*updated, *texture);
}
