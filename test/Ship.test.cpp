#include "Test.h"

#include "../example/meteorcourier/Artwork.h"
#include "../example/meteorcourier/Flight.h"
#include "../example/meteorcourier/Ship.h"
#include "support/WindowTestAccess.h"

namespace
{
    auto CheckFlamePixels(const fungl::Image& image, fungl::Pixel flame, fungl::Pixel tip) -> void
    {
        // Sample inside texels (4, 4) and (4, 7) of the 8x8 flame at flight scale.
        constexpr int x = 130;
        constexpr int flameY = 97;
        constexpr int tipY = 109;
        const auto actualFlame = image.getPixel(x, flameY);
        const auto actualTip = image.getPixel(x, tipY);
        ASSERT_TRUE(actualFlame && actualTip);
        EXPECT_EQ(*actualFlame, flame);
        EXPECT_EQ(*actualTip, tip);
    }

    auto ExpectExhaust(fungl::Window& window, Ship& ship, std::chrono::milliseconds time, fungl::Pixel flame, fungl::Pixel tip) -> void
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

        CheckFlamePixels(*image, flame, tip);

        if (::testing::Test::HasFailure())
        {
            const auto saved = image->savePng(std::format("ship-exhaust-{}ms.png", time.count()));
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
    auto ship = Ship::create({}, *sheet);
    ASSERT_TRUE(ship) << ship.error().message;

    constexpr fungl::Pixel orange{.r = 255, .g = 126, .b = 64};
    constexpr fungl::Pixel yellow{.r = 255, .g = 213, .b = 84};
    constexpr fungl::Pixel red{.r = 255, .g = 78, .b = 107};
    constexpr fungl::Pixel black{};
    constexpr auto frame = 80ms;
    ExpectExhaust(*window, *ship, 0ms, orange, black);
    ExpectExhaust(*window, *ship, frame - 1ms, orange, black);
    ExpectExhaust(*window, *ship, frame, yellow, red);
    ExpectExhaust(*window, *ship, frame, yellow, red);
    ExpectExhaust(*window, *ship, (2 * frame) - 1ms, yellow, red);
    ExpectExhaust(*window, *ship, 2 * frame, orange, black);
}
