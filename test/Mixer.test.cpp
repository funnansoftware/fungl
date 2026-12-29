#include "Test.h"

import std;
import fungl;
import fungl.audio;

namespace
{
    using fungl::audio::Mixer;
    using fungl::audio::Playback;
    using fungl::audio::Sound;
    using Frame = std::array<float, 2>;
    constexpr float HalfVolume = 0.5F;

    auto ExpectFrame(Frame frame, float sample) -> void
    {
        EXPECT_FLOAT_EQ(frame[0], sample);
        EXPECT_FLOAT_EQ(frame[1], sample);
    }

    template <typename T>
    auto ExpectInvalid(const std::expected<T, fungl::Error>& result) -> void
    {
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, fungl::ErrorCode::InvalidOperation);
        EXPECT_FALSE(std::empty(result.error().message));
    }
}

UNIT_TEST(Mixer, OverlappingCopiesHaveIndependentPositionsVolumesAndStops)
{
    constexpr std::array samples{0.5F, -0.25F, 1.0F};
    const auto sound = Sound::fromSamples(samples, Sound::SampleRate);
    ASSERT_TRUE(sound) << sound.error().message;
    Mixer mixer;
    auto first = mixer.play(*sound);
    ASSERT_TRUE(first);
    std::array<Frame, 1> head{};
    mixer.mix(head);
    ExpectFrame(head[0], samples[0]);

    auto second = mixer.play(*sound, HalfVolume);
    ASSERT_TRUE(second);
    auto copy = *first;
    constexpr float quarterVolume = 0.25F;
    ASSERT_TRUE(copy.setVolume(quarterVolume));
    mixer.mix(head);
    ExpectFrame(head[0], (samples[1] * quarterVolume) + (samples[0] * HalfVolume));
    copy.stop();
    EXPECT_FALSE(first->playing());
    ExpectInvalid(first->setVolume(1.0F));
    EXPECT_TRUE(second->playing());

    std::array<Frame, 3> tail{};
    mixer.mix(tail);
    ExpectFrame(tail[0], samples[1] * HalfVolume);
    ExpectFrame(tail[1], samples[2] * HalfVolume);
    ExpectFrame(tail[2], 0);
    EXPECT_FALSE(second->playing());
    ExpectInvalid(second->setVolume(1.0F));
}

UNIT_TEST(Mixer, KeepsSamplesAfterSoundAndHandlesAreGoneAndClampsTheSum)
{
    Mixer mixer;

    {
        constexpr std::array samples{0.75F, -0.75F};
        const auto sound = Sound::fromSamples(samples, Sound::SampleRate);
        ASSERT_TRUE(sound);
        ASSERT_TRUE(mixer.play(*sound));
        ASSERT_TRUE(mixer.play(*sound));
    }

    std::array<Frame, 2> frames{};
    mixer.mix(frames);
    ExpectFrame(frames[0], 1);
    ExpectFrame(frames[1], -1);
    mixer.mix(frames);
    ExpectFrame(frames[0], 0);
    ExpectFrame(frames[1], 0);
}

UNIT_TEST(Mixer, RejectsInvalidVolumesWithoutChangingPlayback)
{
    constexpr std::array samples{0.5F};
    const auto sound = Sound::fromSamples(samples, Sound::SampleRate);
    ASSERT_TRUE(sound);
    Mixer mixer;
    auto playing = mixer.play(*sound, HalfVolume);
    ASSERT_TRUE(playing);

    for (const float volume : {-1.0F, 2.0F, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
    {
        ExpectInvalid(mixer.play(*sound, volume));
        ExpectInvalid(playing->setVolume(volume));
        ExpectInvalid(mixer.setMusicVolume(volume));
        ExpectInvalid(mixer.setEffectsVolume(volume));
    }

    std::array<Frame, 1> frame{};
    mixer.mix(frame);
    ExpectFrame(frame[0], samples[0] * HalfVolume);
    EXPECT_FALSE(playing->playing());
}

UNIT_TEST(Mixer, PausingAnEffectPreservesItsPositionWhileOtherEffectsFinish)
{
    constexpr std::array samples{0.5F, -0.25F};
    const auto sound = Sound::fromSamples(samples, Sound::SampleRate);
    ASSERT_TRUE(sound);
    Mixer mixer;
    const auto effect = mixer.play(*sound);
    ASSERT_TRUE(effect);
    std::array<Frame, 1> frame{};
    mixer.mix(frame);
    effect->pause();
    EXPECT_TRUE(effect->paused());
    EXPECT_FALSE(effect->playing());
    ASSERT_TRUE(effect->setVolume(HalfVolume));
    ASSERT_TRUE(mixer.play(*sound));
    std::array<Frame, 2> other{};
    mixer.mix(other);
    ExpectFrame(other[0], samples[0]);
    ExpectFrame(other[1], samples[1]);
    effect->resume();
    EXPECT_TRUE(effect->playing());
    mixer.mix(frame);
    ExpectFrame(frame.front(), samples[1] * HalfVolume);
    EXPECT_FALSE(effect->playing());
    EXPECT_FALSE(effect->paused());
}

UNIT_TEST(Mixer, StopAllAndDestructionInvalidateOutstandingHandles)
{
    constexpr std::array samples{0.5F};
    const auto sound = Sound::fromSamples(samples, Sound::SampleRate);
    ASSERT_TRUE(sound);
    std::optional<Playback> survivor;

    {
        Mixer mixer;
        auto first = mixer.play(*sound);
        auto second = mixer.play(*sound);
        ASSERT_TRUE(first);
        ASSERT_TRUE(second);
        mixer.stopAll();
        EXPECT_FALSE(first->playing());
        EXPECT_FALSE(second->playing());

        auto next = mixer.play(*sound, 0);
        ASSERT_TRUE(next);
        first->stop();
        EXPECT_TRUE(next->playing());
        survivor = *next;
    }

    EXPECT_FALSE(survivor->playing());
    survivor->stop();
    ExpectInvalid(survivor->setVolume(1.0F));
}
