#include <SDL3/SDL.h>

#include "Test.h"

import std;
import fungl;
import fungl.audio;

namespace
{
    using fungl::audio::AudioDevice;
    using fungl::audio::Playback;
    using fungl::audio::Sound;

    static_assert(!std::copyable<AudioDevice> && std::is_nothrow_move_constructible_v<AudioDevice>);
    static_assert(std::is_nothrow_move_assignable_v<AudioDevice>);

    [[nodiscard]] auto OpenDevice(const char* driver) -> std::expected<AudioDevice, fungl::Error>
    {
        EXPECT_TRUE(SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, driver, SDL_HINT_OVERRIDE));
        auto device = AudioDevice::create();
        SDL_ResetHint(SDL_HINT_AUDIO_DRIVER);
        return device;
    }
}

UNIT_TEST(AudioDevice, FailedOpenCanBeRetriedWithoutAWindow)
{
    const auto failed = OpenDevice("fungl-invalid-driver");
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, fungl::ErrorCode::AudioPlaybackFailed);
    EXPECT_FALSE(std::empty(failed.error().message));
    EXPECT_EQ(SDL_WasInit(SDL_INIT_AUDIO), 0U);
    const auto device = OpenDevice("dummy");
    ASSERT_TRUE(device) << device.error().message;
}

UNIT_TEST(AudioDevice, MoveStopAndShutdownLeaveHandlesSafe)
{
    constexpr std::array samples{0.5F, -0.5F};
    const auto sound = Sound::fromSamples(samples, Sound::SampleRate);
    ASSERT_TRUE(sound);
    std::optional<Playback> survivor;

    {
        auto original = OpenDevice("dummy");
        ASSERT_TRUE(original) << original.error().message;
        auto first = original->play(*sound);
        ASSERT_TRUE(first);
        auto device = std::move(*original);
        const auto closed = original->play(*sound);
        ASSERT_FALSE(closed);
        EXPECT_EQ(closed.error().code, fungl::ErrorCode::InvalidOperation);
        EXPECT_FALSE(original->playMusic("closed.wav"));
        EXPECT_FALSE(original->updateMusic());
        EXPECT_FALSE(original->setMusicVolume(1));
        EXPECT_FALSE(original->setEffectsVolume(1));
        original->stopEffects();
        device.stopAll();
        EXPECT_FALSE(first->playing());
        auto next = device.play(*sound);
        ASSERT_TRUE(next);
        survivor = *next;
    }

    EXPECT_FALSE(survivor->playing());
    EXPECT_EQ(SDL_WasInit(SDL_INIT_AUDIO), 0U);
}
