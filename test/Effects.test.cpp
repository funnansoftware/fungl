#include <SDL3/SDL.h>

#include "Test.h"

#include "../example/meteorcourier/Actions.h"
#include "../example/meteorcourier/Effects.h"
#include "../example/meteorcourier/Simulation.h"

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

namespace
{
    class FlightMusic : public testing::Test
    {
    protected:
        auto SetUp() -> void override
        {
            using std::literals::operator""sv;
            // A short stereo loop keeps the track alive without a real audio device.
            constexpr auto wave =
                "RIFF\x28\0\0\0WAVEfmt \x10\0\0\0\x01\0\x02\0"
                "\x80\xbb\0\0\0\xee\x02\0\x04\0\x10\0"
                "data\x04\0\0\0\0\x40\0\xc0"sv;
            const auto path = std::filesystem::temp_directory_path() / std::format("fungl-effects-{}.wav", std::random_device{}());
            std::ofstream file{path, std::ios::binary | std::ios::noreplace};
            ASSERT_TRUE(file);
            track_ = path;
            file << wave;
            file.close();
            ASSERT_TRUE(file);
        }

        auto TearDown() -> void override
        {
            if (!std::empty(track_))
            {
                EXPECT_TRUE(std::filesystem::remove(track_));
            }
        }

        [[nodiscard]] auto track() const -> const std::filesystem::path&
        {
            return track_;
        }

    private:
        std::filesystem::path track_;
    };
}

UNIT_TEST_F(FlightMusic, FocusLossPausesTheSameTrackAndRelaunchKeepsBothVolumes)
{
    using namespace std::chrono_literals;
    using enum Flight::Phase;
    ASSERT_TRUE(SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE));
    auto effects = Effects::create();
    SDL_ResetHint(SDL_HINT_AUDIO_DRIVER);
    ASSERT_TRUE(effects) << effects.error().message;

    Simulation simulation;
    constexpr auto launch = 50ms;
    std::ignore = simulation.advance(launch, {.start = true});
    effects->transition(Ready, simulation.state().phase, track());
    const auto original = effects->music;

    if (!original)
    {
        FAIL() << "No music on launch";
    }

    ASSERT_TRUE(original->playing());
    effects->update({.musicVolume = true});
    EXPECT_EQ(effects->musicPercent, 75);
    EXPECT_EQ(effects->effectsPercent, 100);

    effects->play({.pickups = 2});
    simulation.loseFocus();
    effects->transition(Flying, simulation.state().phase, track());
    EXPECT_TRUE(original->paused());
    effects->update({.effectsVolume = true});
    effects->update({.effectsVolume = true});
    EXPECT_TRUE(original->paused());

    std::ignore = simulation.advance(1s, {.start = true});
    effects->transition(Paused, simulation.state().phase, track());
    EXPECT_TRUE(original->playing());

    effects->transition(Flying, Wrecked, track());
    EXPECT_FALSE(original->playing());
    EXPECT_FALSE(effects->music);
    effects->transition(Wrecked, Flying, track());
    const auto restarted = effects->music;
    EXPECT_TRUE(restarted && restarted->playing());
    EXPECT_EQ(effects->musicPercent, 75);
    EXPECT_EQ(effects->effectsPercent, 50);
}
