#include "Test.h"

import std;
import fungl;

namespace
{
    using fungl::AnimationMode;
    using fungl::SpriteAnimation;
    using fungl::SpriteFrame;
    using std::chrono::nanoseconds;
    using namespace std::chrono_literals;

    constexpr std::array Frames{
        SpriteFrame{.source = {.width = 8, .height = 8}, .duration = 10ms},
        SpriteFrame{.source = {.x = 8, .width = 8, .height = 8}, .duration = 20ms},
        SpriteFrame{.source = {.y = 8, .width = 16, .height = 8}, .duration = 30ms},
    };
}

UNIT_TEST(SpriteAnimation, OwnsTheFramesAndLoopsAtExactBoundaries)
{
    auto frames = Frames;
    auto animation = SpriteAnimation::create(frames);
    ASSERT_TRUE(animation) << animation.error().message;
    frames = {};
    EXPECT_EQ(animation->source(), Frames.front().source);
    EXPECT_FLOAT_EQ(animation->getSpeed(), 1.0F);

    animation->advance(Frames.front().duration - 1ns);
    EXPECT_EQ(animation->frameIndex(), 0U);
    animation->advance(1ns);
    EXPECT_EQ(animation->source(), Frames[1].source);
    animation->advance(Frames[1].duration);
    EXPECT_EQ(animation->source(), Frames.back().source);
    animation->advance(Frames.back().duration);
    EXPECT_EQ(animation->frameIndex(), 0U);
    EXPECT_FALSE(animation->finished());
}

UNIT_TEST(SpriteAnimation, SkipsWholeCyclesWithoutLosingTheRemainder)
{
    constexpr std::array frames{SpriteFrame{.duration = 1ns}, SpriteFrame{.duration = 1ns}};
    auto animation = SpriteAnimation::create(frames);
    ASSERT_TRUE(animation) << animation.error().message;

    // The largest nanosecond count is odd. Adding it again would overflow a running total.
    animation->advance(nanoseconds::max());
    EXPECT_EQ(animation->frameIndex(), 1U);
    animation->advance(nanoseconds::max());
    EXPECT_EQ(animation->frameIndex(), 0U);
}

UNIT_TEST(SpriteAnimation, ScalesLongUpdatesBeforeWrappingOrFinishing)
{
    constexpr std::array frames{SpriteFrame{.duration = 2ns}, SpriteFrame{.duration = 1ns}};
    auto loop = SpriteAnimation::create(frames);
    ASSERT_TRUE(loop) << loop.error().message;
    ASSERT_TRUE(loop->setSpeed(2.0F));

    // Twice the largest count leaves two ticks in a three-tick loop.
    loop->advance(nanoseconds::max());
    EXPECT_EQ(loop->frameIndex(), 1U);
    EXPECT_FALSE(loop->finished());

    auto once = SpriteAnimation::create(frames, AnimationMode::Once);
    ASSERT_TRUE(once) << once.error().message;
    ASSERT_TRUE(once->setSpeed(std::numeric_limits<float>::max()));
    once->advance(nanoseconds::max());
    EXPECT_TRUE(once->finished());
    EXPECT_EQ(once->frameIndex(), 1U);
}

UNIT_TEST(SpriteAnimation, PausePreservesPartialProgressAndIgnoresBackwardsTime)
{
    auto animation = SpriteAnimation::create(Frames);
    ASSERT_TRUE(animation) << animation.error().message;
    constexpr auto remaining = 5ms;
    animation->advance(Frames.front().duration + Frames[1].duration - remaining);
    animation->pause();
    EXPECT_TRUE(animation->paused());
    animation->advance(1s);
    EXPECT_EQ(animation->frameIndex(), 1U);
    animation->resume();
    EXPECT_FALSE(animation->paused());
    animation->advance(nanoseconds::min());
    animation->advance(0ns);
    animation->advance(remaining);
    EXPECT_EQ(animation->frameIndex(), 2U);
}

UNIT_TEST(SpriteAnimation, PlaysTheEntireLastFrameOnceAndHoldsItUntilRestart)
{
    auto animation = SpriteAnimation::create(Frames, AnimationMode::Once);
    ASSERT_TRUE(animation) << animation.error().message;
    constexpr auto duration = 60ms;
    animation->advance(duration - 1ns);
    EXPECT_EQ(animation->source(), Frames.back().source);
    EXPECT_FALSE(animation->finished());
    animation->advance(1ns);
    EXPECT_TRUE(animation->finished());
    animation->advance(1s);
    EXPECT_EQ(animation->source(), Frames.back().source);
    animation->restart();
    EXPECT_FALSE(animation->finished());
    EXPECT_EQ(animation->frameIndex(), 0U);
    animation->advance(nanoseconds::max());
    EXPECT_TRUE(animation->finished());
    EXPECT_EQ(animation->frameIndex(), 2U);
}

UNIT_TEST(SpriteAnimation, SpeedChangesOnlyAffectFutureTimeAndKeepFractionalNanoseconds)
{
    auto animation = SpriteAnimation::create(Frames);
    ASSERT_TRUE(animation) << animation.error().message;
    animation->advance(Frames.front().duration - 1ns);
    ASSERT_TRUE(animation->setSpeed(0.5F));
    animation->advance(1ns);
    EXPECT_EQ(animation->frameIndex(), 0U);
    animation->advance(1ns);
    EXPECT_EQ(animation->frameIndex(), 1U);
    ASSERT_TRUE(animation->setSpeed(2.0F));
    animation->pause();
    animation->restart();
    EXPECT_FALSE(animation->paused());
    EXPECT_EQ(animation->frameIndex(), 0U);
    EXPECT_FLOAT_EQ(animation->getSpeed(), 2.0F);
    animation->advance(Frames.front().duration / 2);
    EXPECT_EQ(animation->frameIndex(), 1U);
}

UNIT_TEST(SpriteAnimation, FractionalSpeedGivesTheSameFrameAcrossSplitUpdatesAndAPause)
{
    constexpr std::array frames{SpriteFrame{.duration = 2ns}, SpriteFrame{.duration = 1ns}};
    auto animation = SpriteAnimation::create(frames);
    ASSERT_TRUE(animation) << animation.error().message;
    constexpr float speed = 1.25F;
    ASSERT_TRUE(animation->setSpeed(speed));
    auto uninterrupted = *animation;
    constexpr auto elapsed = 4ns;
    uninterrupted.advance(elapsed);
    EXPECT_EQ(uninterrupted.frameIndex(), 1U);

    animation->advance(2ns);
    EXPECT_EQ(animation->frameIndex(), 1U);
    animation->pause();
    animation->advance(1s);
    animation->resume();
    animation->advance(1ns);
    EXPECT_EQ(animation->frameIndex(), 0U);
    animation->advance(1ns);
    EXPECT_EQ(animation->frameIndex(), uninterrupted.frameIndex());
}

UNIT_TEST(SpriteAnimation, RejectsInvalidSpeedsWithoutReplacingTheCurrentSpeed)
{
    auto animation = SpriteAnimation::create(Frames);
    ASSERT_TRUE(animation) << animation.error().message;
    ASSERT_TRUE(animation->setSpeed(2.0F));

    for (const auto speed : {0.0F, -1.0F, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
    {
        const auto result = animation->setSpeed(speed);
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, fungl::ErrorCode::InvalidAnimation);
        EXPECT_FLOAT_EQ(animation->getSpeed(), 2.0F);
    }
}

UNIT_TEST(SpriteAnimation, RejectsInvalidSequencesAndPlaybackModes)
{
    const auto empty = SpriteAnimation::create({});
    ASSERT_FALSE(empty);
    EXPECT_EQ(empty.error().code, fungl::ErrorCode::InvalidAnimation);

    constexpr auto invalidMode = std::bit_cast<AnimationMode>(std::uint8_t{7});
    const auto unknown = SpriteAnimation::create(Frames, invalidMode);
    ASSERT_FALSE(unknown);
    EXPECT_EQ(unknown.error().code, fungl::ErrorCode::InvalidAnimation);

    for (const auto duration : {0ns, -1ns, nanoseconds::max()})
    {
        auto frames = Frames;
        frames.back().duration = duration;
        const auto animation = SpriteAnimation::create(frames);
        ASSERT_FALSE(animation);
        EXPECT_EQ(animation.error().code, fungl::ErrorCode::InvalidAnimation);
    }
}
