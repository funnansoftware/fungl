#include <SDL3/SDL.h>

#include "Test.h"

import std;
import fungl;
import fungl.audio;

#include "support/MicrophoneTestAccess.h"

namespace
{
    using fungl::audio::Microphone;

    auto CheckFormat(SDL_AudioStream* stream) -> void
    {
        SDL_AudioSpec format{};
        ASSERT_TRUE(SDL_GetAudioStreamFormat(stream, &format, nullptr));
        ASSERT_EQ(format.format, SDL_AUDIO_F32);
        ASSERT_EQ(format.channels, 1);
        ASSERT_EQ(format.freq, Microphone::SampleRate);
    }

    [[nodiscard]] auto Ramp(std::size_t count) -> std::vector<float>
    {
        std::vector<float> samples(count);

        for (const auto i : std::views::iota(0UZ, count))
        {
            samples[i] = static_cast<float>(i) / static_cast<float>(count);
        }

        return samples;
    }

    class MicrophoneStream : public testing::Test
    {
    protected:
        auto SetUp() -> void override
        {
            ASSERT_TRUE(SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE));
            auto opened = Microphone::create();
            ASSERT_TRUE(opened) << opened.error().message;
            input_ = std::make_unique<Microphone>(std::move(*opened));
            // Pause the producer and drain any initial silence. Puts below
            // synchronously exercise the same conversion and callback as capture.
            ASSERT_TRUE(SDL_PauseAudioStreamDevice(stream()));
            ASSERT_TRUE(SDL_ClearAudioStream(stream()));
            std::vector<float> drain(Microphone::Capacity);
            ASSERT_TRUE(input().read(drain));
            CheckFormat(stream());
        }

        auto TearDown() -> void override
        {
            input_.reset();
            SDL_ResetHint(SDL_HINT_AUDIO_DRIVER);
        }

        [[nodiscard]] auto stream() const -> SDL_AudioStream*
        {
            return test::MicrophoneStream(input());
        }

        [[nodiscard]] auto input() const -> Microphone&
        {
            return *input_;
        }

    private:
        std::unique_ptr<Microphone> input_;
    };
}

UNIT_TEST_F(MicrophoneStream, ReturnsPartialBlocksInOrderAndLeavesUnusedSpaceAlone)
{
    constexpr std::array signal{0.25F, -0.5F, 1.0F, 0.0F};
    ASSERT_TRUE(SDL_PutAudioStreamData(stream(), std::data(signal), static_cast<int>(std::span{signal}.size_bytes())));
    std::array<float, 3> buffer{};
    const auto head = input().read(buffer);
    ASSERT_TRUE(head);
    EXPECT_EQ(head->count, 3U);
    EXPECT_EQ(head->dropped, 0U);
    EXPECT_TRUE(std::ranges::equal(buffer, std::span{signal}.first(3)));
    const auto tail = input().read(buffer);
    ASSERT_TRUE(tail);
    EXPECT_EQ(tail->count, 1U);
    EXPECT_EQ(buffer[0], signal.back());
    EXPECT_EQ(buffer[1], signal[1]);
    const auto empty = input().read(buffer);
    ASSERT_TRUE(empty);
    EXPECT_EQ(empty->count, 0U);
}

UNIT_TEST_F(MicrophoneStream, KeepsNewestSamplesAndReportsOverflowOnce)
{
    constexpr std::size_t excess = 13;
    const auto samples = Ramp(Microphone::Capacity + excess);
    ASSERT_TRUE(SDL_PutAudioStreamData(stream(), std::data(samples), static_cast<int>(std::span{samples}.size_bytes())));
    std::vector<float> output(std::size(samples));
    const auto result = input().read(output);
    ASSERT_TRUE(result);
    EXPECT_EQ(result->count, Microphone::Capacity);
    EXPECT_EQ(result->dropped, excess);
    EXPECT_TRUE(std::ranges::equal(std::span{output}.first(Microphone::Capacity), std::span{samples}.subspan(excess)));
    const auto next = input().read(output);
    ASSERT_TRUE(next);
    EXPECT_EQ(next->dropped, 0U);
    EXPECT_EQ(next->count, 0U);
}

UNIT_TEST_F(MicrophoneStream, NormalizesOvershootAndSilencesNonFiniteSamples)
{
    constexpr std::array signal{-1.25F, 1.5F, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()};
    constexpr std::array expected{-1.0F, 1.0F, 0.0F, 0.0F};
    ASSERT_TRUE(SDL_PutAudioStreamData(stream(), std::data(signal), static_cast<int>(std::span{signal}.size_bytes())));
    std::array<float, std::size(signal)> output{};
    const auto result = input().read(output);
    ASSERT_TRUE(result);
    ASSERT_EQ(result->count, std::size(expected));
    EXPECT_EQ(output, expected);
}

UNIT_TEST_F(MicrophoneStream, DisconnectClosesOnlyTheMatchingInputAndAllowsReopening)
{
    auto output = fungl::audio::AudioDevice::create();
    ASSERT_TRUE(output);
    SDL_Event removed{};
    removed.adevice.type = SDL_EVENT_AUDIO_DEVICE_REMOVED;
    removed.adevice.which = SDL_GetAudioStreamDevice(stream());
    ASSERT_NE(removed.adevice.which, 0U);
    ASSERT_TRUE(SDL_PushEvent(&removed));
    std::array<float, 1> samples{};
    ASSERT_TRUE(input().read(samples));
    removed.adevice.recording = true;
    ASSERT_TRUE(SDL_PushEvent(&removed));
    const auto failed = input().read(samples);
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, fungl::ErrorCode::AudioCaptureFailed);
    EXPECT_FALSE(input().isOpen());
    const auto sound = fungl::audio::Sound::fromSamples(samples, Microphone::SampleRate);
    ASSERT_TRUE(sound);
    ASSERT_TRUE(output->play(*sound));
    auto reopened = Microphone::create();
    ASSERT_TRUE(reopened);
    ASSERT_TRUE(reopened->read(samples));
}
