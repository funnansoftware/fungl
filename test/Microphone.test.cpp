#include <SDL3/SDL.h>

#include "Test.h"

import std;
import fungl;
import fungl.audio;

#include "support/TestFont.h"

namespace
{
    using fungl::audio::AudioDevice;
    using fungl::audio::RecordingDevice;
    using fungl::audio::Sound;
    using Input = fungl::audio::Microphone;
    constexpr std::size_t BlockSize = 32;

    static_assert(!std::copyable<Input> && std::is_nothrow_move_constructible_v<Input>);
    static_assert(std::is_nothrow_move_assignable_v<Input>);
    static_assert(std::copyable<RecordingDevice>);

    class Microphone : public testing::Test
    {
    protected:
        auto SetUp() -> void override
        {
            ASSERT_EQ(SDL_WasInit(SDL_INIT_AUDIO), 0U);
            ASSERT_TRUE(SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE));
        }

        auto TearDown() -> void override
        {
            SDL_ResetHint(SDL_HINT_AUDIO_DRIVER);
            SDL_ResetHint(SDL_HINT_AUDIO_DISK_INPUT_FILE);
            EXPECT_EQ(SDL_WasInit(SDL_INIT_AUDIO), 0U);
        }

        // SDL's disk driver has one input, which plays this file. Not every SDL build includes the driver.
        [[nodiscard]] static auto recordFrom(const std::filesystem::path& file) -> bool
        {
            constexpr std::string_view disk{"disk"};
            const auto drivers = std::views::iota(0, SDL_GetNumAudioDrivers()) | std::views::transform(SDL_GetAudioDriver);
            const auto name = file.u8string();
            const std::string utf8{std::begin(name), std::end(name)};
            return std::ranges::contains(drivers, disk) && SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, std::data(disk), SDL_HINT_OVERRIDE)
                   && SDL_SetHintWithPriority(SDL_HINT_AUDIO_DISK_INPUT_FILE, utf8.c_str(), SDL_HINT_OVERRIDE);
        }

        // A stereo request makes SDL reopen the input. Without its file, SDL has to report the input as disconnected.
        [[nodiscard]] static auto loseInput() -> bool
        {
            constexpr SDL_AudioSpec stereo{.format = SDL_AUDIO_F32, .channels = 2, .freq = Input::SampleRate};
            const bool lost = recordFrom("fungl-missing-input") && SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_RECORDING, &stereo) == 0;
            SDL_PumpEvents();
            return lost;
        }
    };
}

UNIT_TEST_F(Microphone, InitializationFailureLeavesEnumerationAndCaptureRetryable)
{
    ASSERT_TRUE(SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "fungl-invalid-driver", SDL_HINT_OVERRIDE));
    const auto devices = Input::devices();
    ASSERT_FALSE(devices);
    EXPECT_EQ(devices.error().code, fungl::ErrorCode::AudioCaptureFailed);
    const auto failed = Input::create();
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, fungl::ErrorCode::AudioCaptureFailed);
    EXPECT_FALSE(std::empty(failed.error().message));
    EXPECT_EQ(SDL_WasInit(SDL_INIT_AUDIO), 0U);

    ASSERT_TRUE(SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE));
    const auto retry = Input::create();
    ASSERT_TRUE(retry) << retry.error().message;
    EXPECT_TRUE(retry->isOpen());
}

UNIT_TEST_F(Microphone, SelectedDeviceAndCaptureOwnTheirLifetimes)
{
    auto devices = Input::devices();
    ASSERT_TRUE(devices) << devices.error().message;
    ASSERT_FALSE(std::empty(*devices));
    std::optional<RecordingDevice> selected{devices->front()};
    devices->clear();
    EXPECT_FALSE(std::empty(selected->name()));
    auto input = Input::create(*selected);
    ASSERT_TRUE(input) << input.error().message;
    selected.reset();
    EXPECT_TRUE(input->isOpen());

    // A nonblocking read can precede the first callback or return a partial block.
    std::array<float, BlockSize> samples{};
    const auto read = input->read(samples);
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_LE(read->count, std::size(samples));
}

UNIT_TEST_F(Microphone, MovesTransferCaptureAndCloseIsIdempotent)
{
    auto original = Input::create();
    ASSERT_TRUE(original) << original.error().message;
    auto moved = std::move(*original);
    EXPECT_FALSE(original->isOpen());
    auto source = Input::create();
    ASSERT_TRUE(source) << source.error().message;
    moved = std::move(*source);
    EXPECT_FALSE(source->isOpen());
    EXPECT_TRUE(moved.isOpen());

    std::array<float, BlockSize> samples{};
    ASSERT_TRUE(moved.read(samples));
    moved.close();
    moved.close();
    EXPECT_FALSE(moved.isOpen());
    const auto closed = moved.read(samples);
    ASSERT_FALSE(closed);
    EXPECT_EQ(closed.error().code, fungl::ErrorCode::InvalidOperation);
    EXPECT_EQ(SDL_WasInit(SDL_INIT_AUDIO), 0U);
}

UNIT_TEST_F(Microphone, CaptureAndPlaybackCanCloseIndependently)
{
    constexpr std::array effect{0.5F, -0.5F};
    const auto sound = Sound::fromSamples(effect, Sound::SampleRate);
    ASSERT_TRUE(sound);
    auto input = Input::create();
    ASSERT_TRUE(input) << input.error().message;
    std::array<float, BlockSize> samples{};

    {
        auto output = AudioDevice::create();
        ASSERT_TRUE(output) << output.error().message;
        ASSERT_TRUE(output->play(*sound));
        ASSERT_TRUE(input->read(samples));
        input->close();
        ASSERT_TRUE(output->play(*sound));
        input = Input::create();
        ASSERT_TRUE(input) << input.error().message;
        ASSERT_TRUE(output->play(*sound));
    }

    EXPECT_TRUE(input->isOpen());
    EXPECT_TRUE(input->read(samples));
}

UNIT_TEST_F(Microphone, ReportsTheLossOfTheOnlyInput)
{
    if (!recordFrom(test::FontPath()))
    {
        GTEST_SKIP() << "SDL was built without its disk driver";
    }

    auto input = Input::create();
    ASSERT_TRUE(input) << input.error().message;
    ASSERT_TRUE(loseInput());
    std::array<float, BlockSize> samples{};
    const auto lost = input->read(samples);
    ASSERT_FALSE(lost);
    EXPECT_EQ(lost.error().code, fungl::ErrorCode::AudioCaptureFailed);
    EXPECT_FALSE(input->isOpen());
}

UNIT_TEST_F(Microphone, OpensOnlyWhileAnInputIsConnected)
{
    if (!recordFrom(test::FontPath()))
    {
        GTEST_SKIP() << "SDL was built without its disk driver";
    }

    auto input = Input::create();
    ASSERT_TRUE(input) << input.error().message;
    ASSERT_TRUE(loseInput());

    // SDL would still open its silent stand-in here.
    const auto missing = Input::create();
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, fungl::ErrorCode::AudioCaptureFailed);

    // SDL looks for inputs again once the last capture is closed.
    input->close();
    EXPECT_TRUE(recordFrom(test::FontPath()) && Input::create());
}

UNIT_TEST_F(Microphone, KeepsRecordingWhenAnotherInputDisappears)
{
    auto input = Input::create();
    ASSERT_TRUE(input) << input.error().message;
    SDL_Event removed{};
    removed.adevice.type = SDL_EVENT_AUDIO_DEVICE_REMOVED;
    removed.adevice.recording = true;
    ASSERT_TRUE(SDL_PushEvent(&removed)) << SDL_GetError();
    SDL_FlushEvent(SDL_EVENT_AUDIO_DEVICE_REMOVED);
    std::array<float, BlockSize> samples{};
    EXPECT_TRUE(input->read(samples));
    EXPECT_TRUE(input->isOpen());
}
