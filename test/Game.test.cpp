#include "Test.h"

#include "../example/meteorcourier/Game.h"

UNIT_TEST(Game, ScalesMovementByElapsedTimeAndClampsEachAxis)
{
    constexpr fungl::Point downLeft{.x = -0.75F, .y = 0.5F};
    constexpr float quarterSecond = 0.25F;
    Game game;
    game.start();
    std::ignore = game.update(quarterSecond, downLeft);
    EXPECT_EQ(game.state().ship, (fungl::Point{.x = 565, .y = 614}));

    // Keep moving left along the bottom edge until the ship reaches the corner.
    std::ignore = game.update(1, downLeft);
    EXPECT_EQ(game.state().ship, (fungl::Point{.x = 265, .y = 666}));
    std::ignore = game.update(1, downLeft);
    EXPECT_EQ(game.state().ship, (fungl::Point{.x = 42, .y = 666}));
}

UNIT_TEST(Game, MeteorDamageRequiresOverlap)
{
    Game game;
    game.start();

    // After one second the meteor is at (885, 520). The two radii sum to 56.
    const auto contact = game.update(1.0F, {.x = 0.6125F, .y = 0.03F});
    ASSERT_EQ(game.state().ship, (fungl::Point{.x = 885, .y = 576}));
    EXPECT_FALSE(contact.hit);
    EXPECT_TRUE(game.update(0.01F, {}).hit);
}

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
