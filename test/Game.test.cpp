#include "Test.h"

#include "../example/meteorcourier/Game.h"

UNIT_TEST(Game, ReportsAPickupOnceWhileTheCrystalFlashPersists)
{
    Game game;
    game.start();

    // Meet the first crystal as it falls just left of the launch point.
    const auto pickup = game.update(0.65F, {.x = -0.19F, .y = -0.97F});
    EXPECT_EQ(pickup.pickups, 1);
    EXPECT_FALSE(pickup.hit);
    EXPECT_EQ(game.update(0.01F, {}).pickups, 0);
    EXPECT_GT(game.state().flash, 0);
}

UNIT_TEST(Game, ReportsDamageOnceAcrossPauseAndResume)
{
    Game game;
    game.start();

    // Fly into the meteor on the right.
    const auto collision = game.update(0.65F, {.x = 0.94F, .y = -0.35F});
    EXPECT_TRUE(collision.hit);
    EXPECT_EQ(collision.pickups, 0);
    game.pause();
    EXPECT_FALSE(game.update(0.01F, {}).hit);
    game.start();
    EXPECT_FALSE(game.update(0.01F, {}).hit);
    EXPECT_GT(game.state().shield, 0);
}
