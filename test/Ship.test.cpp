#include "Test.h"

#include "../example/meteorcourier/Artwork.h"
#include "../example/meteorcourier/Flight.h"
#include "../example/meteorcourier/Ship.h"
#include "support/WindowTestAccess.h"

namespace
{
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

    auto ExpectShip(fungl::Window& window, Ship& ship, std::chrono::milliseconds time, fungl::Pixel flame, fungl::Pixel tip,
                    fungl::Pixel hull = Cockpit) -> void
    {
        SCOPED_TRACE(std::format("animation time {} ms", time.count()));
        constexpr fungl::Point center{.x = 128, .y = 48};
        const Flight flight{.phase = Flight::Phase::Flying, .ship = center, .bodies = {}};
        const auto updated = ship.update(flight, time);
        ASSERT_TRUE(updated) << updated.error().message;
        window.clear();
        window.draw(ship.scene());
        const auto displayed = window.display();
        ASSERT_TRUE(displayed) << displayed.error().message;
        const auto image = test::CaptureFrame(window);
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
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    const auto sheet = art::SpriteSheet();
    ASSERT_TRUE(sheet) << sheet.error().message;
    auto ship = Ship::create(*sheet);
    ASSERT_TRUE(ship) << ship.error().message;

    constexpr fungl::Pixel orange{.r = 255, .g = 126, .b = 64};
    constexpr fungl::Pixel yellow{.r = 255, .g = 213, .b = 84};
    constexpr fungl::Pixel red{.r = 255, .g = 78, .b = 107};
    constexpr fungl::Pixel black{};
    constexpr auto frame = 80ms;
    ExpectShip(*window, *ship, 0ms, orange, black);
    ExpectShip(*window, *ship, frame - 1ms, orange, black);
    ExpectShip(*window, *ship, frame, yellow, red);
    ExpectShip(*window, *ship, frame, yellow, red);
    ExpectShip(*window, *ship, (2 * frame) - 1ms, yellow, red);
    ExpectShip(*window, *ship, 2 * frame, orange, black);
}

GPU_TEST(Ship, KeepsTheLastGoodHullAndExhaustWhenReloadFails)
{
    using namespace std::chrono_literals;
    auto window = fungl::Window::create();
    ASSERT_TRUE(window) << window.error().message;
    const auto sheet = art::SpriteSheet();
    ASSERT_TRUE(sheet) << sheet.error().message;
    auto ship = Ship::create(*sheet);
    ASSERT_TRUE(ship) << ship.error().message;

    constexpr auto frame = 80ms;
    constexpr fungl::Pixel yellow{.r = 255, .g = 213, .b = 84};
    constexpr fungl::Pixel red{.r = 255, .g = 78, .b = 107};
    const auto corrupt = ship->replaceHull({});
    ASSERT_FALSE(corrupt);
    EXPECT_EQ(corrupt.error().code, fungl::ErrorCode::ImageLoadFailed);
    EXPECT_FALSE(ship->custom());
    ExpectShip(*window, *ship, frame, yellow, red);

    constexpr fungl::Size size{.width = art::TileSize, .height = art::TileSize};
    constexpr fungl::Pixel green{.g = 255};
    const auto design = fungl::Image::create(size, green);
    ASSERT_TRUE(design) << design.error().message;
    const auto png = design->encodePng();
    ASSERT_TRUE(png) << png.error().message;
    const auto installed = ship->replaceHull(*png);
    ASSERT_TRUE(installed) << installed.error().message;
    EXPECT_TRUE(ship->custom());
    ExpectShip(*window, *ship, frame, yellow, red, green);

    const auto reject = [&](fungl::Size dimensions, fungl::Pixel color)
    {
        const auto invalid = fungl::Image::create(dimensions, color);
        ASSERT_TRUE(invalid) << invalid.error().message;
        const auto bytes = invalid->encodePng();
        ASSERT_TRUE(bytes) << bytes.error().message;
        const auto rejected = ship->replaceHull(*bytes);
        ASSERT_FALSE(rejected);
        EXPECT_EQ(rejected.error().code, fungl::ErrorCode::InvalidImage);
        EXPECT_TRUE(ship->custom());
        ExpectShip(*window, *ship, frame, yellow, red, green);
    };

    reject(size, {.a = 0});
    reject({.width = art::TileSize, .height = 1}, red);
}
