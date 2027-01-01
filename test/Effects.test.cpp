#include <SDL3/SDL.h>

#include "Test.h"

#include "../example/meteorcourier/Actions.h"
#include "../example/meteorcourier/Effects.h"

UNIT_TEST(Effects, PauseStopsEffectsAndRelaunchKeepsTheVolume)
{
    using enum Flight::Phase;
    ASSERT_TRUE(SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE));
    auto effects = Effects::create();
    SDL_ResetHint(SDL_HINT_AUDIO_DRIVER);
    ASSERT_TRUE(effects) << effects.error().message;

    effects->transition(Ready, Flying, {});
    effects->update({.effectsVolume = true});
    const auto pickup = effects->device.play(effects->pickup);
    ASSERT_TRUE(pickup) << pickup.error().message;
    effects->transition(Flying, Paused, {});
    EXPECT_FALSE(pickup->playing());

    effects->transition(Paused, Flying, {});
    const auto impact = effects->device.play(effects->impact);
    ASSERT_TRUE(impact) << impact.error().message;
    effects->transition(Flying, Wrecked, {});
    const auto lastHit = effects->device.play(effects->impact);
    ASSERT_TRUE(lastHit) << lastHit.error().message;
    effects->suspend();
    EXPECT_FALSE(lastHit->playing());
    effects->transition(Wrecked, Flying, {});
    EXPECT_FALSE(impact->playing());
    EXPECT_EQ(effects->effectsPercent, 75);
}
