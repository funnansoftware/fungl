#ifndef __EMSCRIPTEN__
#include <SDL3/SDL.h>
#endif

#include "Test.h"

import std;
import fungl;
import fungl.audio;

namespace
{
    using fungl::audio::Mixer;
    using fungl::audio::Playback;
    using fungl::audio::Sound;
    using std::literals::operator""sv;
    using Frame = std::array<float, 2>;

    // Three stereo frames make a skipped or duplicated sample visible across buffer wraps.
    constexpr auto Stereo48Khz = "\x01\0\x02\0\x80\xbb\0\0\0\xee\x02\0\x04\0\x10\0"sv;
    constexpr auto Pcm = "\0\x40\0\xc0\0\x20\0\0\0\0\0\xe0"sv;
    constexpr std::array Frames{Frame{0.5F, -0.5F}, Frame{0.25F, 0}, Frame{0, -0.25F}};
    constexpr float Half = 0.5F;

    auto WriteLength(std::ostream& file, std::uint32_t length) -> void
    {
        constexpr std::array shifts{0U, 8U, 16U, 24U};

        for (const auto shift : shifts)
        {
            file.put(static_cast<char>(length >> shift));
        }
    }

    class Music : public testing::Test
    {
    protected:
        auto SetUp() -> void override
        {
            const auto directory = std::filesystem::temp_directory_path() / ("fungl-music-" + std::to_string(std::random_device{}()));
            ASSERT_TRUE(std::filesystem::create_directory(directory));
            path_ = directory / u8"F\u00FCngl.wav";
            writeTrack(Stereo48Khz, 1, Pcm);
        }

        auto TearDown() -> void override
        {
            if (!std::empty(path_))
            {
                EXPECT_TRUE(std::filesystem::remove(path_));
                EXPECT_TRUE(std::filesystem::remove(path_.parent_path()));
            }
        }

        auto writeTrack(std::string_view format, std::uint32_t repeats, std::string_view pcm) const -> void
        {
            constexpr std::uint32_t headerBytes = 36;
            const auto bytes = repeats * static_cast<std::uint32_t>(std::size(pcm));
            std::ofstream file{path_, std::ios::binary};
            ASSERT_TRUE(file);
            file << "RIFF";
            WriteLength(file, headerBytes + bytes);
            file << "WAVEfmt \x10\0\0\0"sv << format << "data";
            WriteLength(file, bytes);

            for (std::uint32_t i = 0; i < repeats; ++i)
            {
                file << pcm;
            }

            file.close();
            ASSERT_TRUE(file);
        }

        [[nodiscard]] auto path() const -> const std::filesystem::path&
        {
            return path_;
        }

    private:
        std::filesystem::path path_;
    };
}

UNIT_TEST_F(Music, EndsAfterTheLastFrameAndLeavesSilence)
{
    Mixer mixer;
    const auto track = mixer.playMusic(path());
    ASSERT_TRUE(track) << track.error().message;
    std::array<Frame, 4> output{};
    mixer.mix(output);
    EXPECT_TRUE(std::ranges::equal(std::span{output}.first(std::size(Frames)), Frames));
    EXPECT_EQ(output.back(), Frame{});
    EXPECT_FALSE(track->playing());
    EXPECT_FALSE(track->paused());
    track->resume();
    EXPECT_FALSE(track->playing());
    EXPECT_FALSE(track->setVolume(Half));
    EXPECT_TRUE(mixer.updateMusic());
}

UNIT_TEST_F(Music, LoopsAcrossBlocksAndResumesAtTheNextFrame)
{
    Mixer mixer;
    auto track = mixer.playMusic(path(), {.loop = true});
    ASSERT_TRUE(track) << track.error().message;
    std::array<Frame, 4> output{};
    mixer.mix(output);
    EXPECT_EQ(output, (std::array{Frames[0], Frames[1], Frames[2], Frames[0]}));
    auto copy = *track;
    copy.pause();
    EXPECT_TRUE(track->paused());
    EXPECT_FALSE(track->playing());
    ASSERT_TRUE(mixer.updateMusic());
    mixer.mix(output);
    EXPECT_EQ(output, (std::array<Frame, 4>{}));
    track->resume();
    EXPECT_TRUE(copy.playing());
    EXPECT_FALSE(copy.paused());
    mixer.mix(output);
    EXPECT_EQ(output, (std::array{Frames[1], Frames[2], Frames[0], Frames[1]}));
    copy.stop();
    track->resume();
    EXPECT_FALSE(track->playing());
}

UNIT_TEST_F(Music, RefillsBoundedBlocksAndRecoversFromStarvationWithoutSkipping)
{
    constexpr std::uint32_t repeats = 15001;
    constexpr std::size_t frameCount = repeats * std::size(Frames);
    ASSERT_NO_FATAL_FAILURE(writeTrack(Stereo48Khz, repeats, Pcm));
    Mixer mixer;
    const auto track = mixer.playMusic(path());
    ASSERT_TRUE(track) << track.error().message;
    std::vector<Frame> block(frameCount);
    mixer.mix(block);
    const auto silence = std::ranges::find(block, Frame{});
    ASSERT_NE(silence, std::begin(block));
    ASSERT_NE(silence, std::end(block));
    EXPECT_TRUE(track->playing());
    ASSERT_TRUE(std::ranges::all_of(silence, std::end(block), [](Frame frame) { return frame == Frame{}; }));
    auto position = static_cast<std::size_t>(silence - std::begin(block));

    // An odd block size forces partial refills that cross the end of the ring.
    constexpr std::size_t chunk = 997;

    while (position < frameCount)
    {
        ASSERT_TRUE(track->playing());
        ASSERT_TRUE(mixer.updateMusic());
        const auto output = std::span{block}.subspan(position, std::min(chunk, frameCount - position));
        mixer.mix(output);
        position += std::size(output);
    }

    for (const auto i : std::views::iota(0UZ, frameCount))
    {
        ASSERT_EQ(block[i], Frames[i % std::size(Frames)]) << i;
    }

    EXPECT_FALSE(track->playing());
}

UNIT_TEST_F(Music, ConvertsMonoAcrossDecoderBlocksAndDrainsTheResampler)
{
    constexpr auto mono24Khz = "\x01\0\x01\0\xc0\x5d\0\0\x80\xbb\0\0\x02\0\x10\0"sv;
    constexpr std::uint32_t repeats = 2501;
    ASSERT_NO_FATAL_FAILURE(writeTrack(mono24Khz, repeats, "\0\x40"sv));
    const auto reference = Sound::create(path());
    ASSERT_TRUE(reference);
    Mixer mixer;
    const auto track = mixer.playMusic(path());
    ASSERT_TRUE(track) << track.error().message;
    std::vector<Frame> output(repeats * 2UZ);
    mixer.mix(output);
    EXPECT_FALSE(track->playing());
    const auto samples = reference->samples();
    ASSERT_EQ(std::size(samples), 2 * std::size(output));

    for (const auto i : std::views::iota(0UZ, std::size(output)))
    {
        ASSERT_FLOAT_EQ(output[i][0], samples[i * 2]);
        ASSERT_FLOAT_EQ(output[i][1], samples[(i * 2) + 1]);
    }
}

UNIT_TEST_F(Music, ResamplingATinyLoopMatchesAContinuousSource)
{
    constexpr auto mono44Khz = "\x01\0\x01\0\x44\xac\0\0\x88\x58\x01\0\x02\0\x10\0"sv;
    constexpr std::uint32_t repeats = 4000;
    ASSERT_NO_FATAL_FAILURE(writeTrack(mono44Khz, repeats, Pcm));
    const auto reference = Sound::create(path());
    ASSERT_TRUE(reference);
    ASSERT_NO_FATAL_FAILURE(writeTrack(mono44Khz, 1, Pcm));
    Mixer mixer;
    const auto track = mixer.playMusic(path(), {.loop = true});
    ASSERT_TRUE(track) << track.error().message;
    constexpr std::size_t frames = 20000;
    constexpr std::size_t portion = 10000;
    std::vector<Frame> output(frames);
    mixer.mix(std::span{output}.first(portion));
    ASSERT_TRUE(mixer.updateMusic());
    mixer.mix(std::span{output}.subspan(portion));
    const auto samples = reference->samples();
    ASSERT_GE(std::size(samples), 2 * frames);

    for (const auto i : std::views::iota(0UZ, frames))
    {
        ASSERT_NEAR(output[i][0], samples[i * 2], 0.00001F) << i;
        ASSERT_NEAR(output[i][1], samples[(i * 2) + 1], 0.00001F) << i;
    }
}

UNIT_TEST_F(Music, ReportsCorruptSamplesOnRefillAndAllowsAnotherTrack)
{
    constexpr auto monoFloat48Khz = "\x03\0\x01\0\x80\xbb\0\0\0\xee\x02\0\x04\0\x20\0"sv;
    constexpr std::size_t halfSecond = Sound::SampleRate / 2;
    std::string pcm(halfSecond * sizeof(float), '\0');
    pcm += "\0\0\xc0\x7f"sv; // A quiet NaN beyond the initial buffer.
    ASSERT_NO_FATAL_FAILURE(writeTrack(monoFloat48Khz, 1, pcm));
    Mixer mixer;
    const auto track = mixer.playMusic(path());
    ASSERT_TRUE(track) << track.error().message;
    std::vector<Frame> output(halfSecond);
    mixer.mix(output);
    const auto refill = mixer.updateMusic();
    ASSERT_FALSE(refill);
    EXPECT_EQ(refill.error().code, fungl::ErrorCode::SoundLoadFailed);
    EXPECT_FALSE(track->playing());
    ASSERT_NO_FATAL_FAILURE(writeTrack(Stereo48Khz, 1, Pcm));
    EXPECT_TRUE(mixer.playMusic(path()));
}

UNIT_TEST_F(Music, MusicAndEffectVolumesMultiplyPerVoiceBeforeClipping)
{
    Mixer mixer;
    const auto track = mixer.playMusic(path(), {.loop = true, .volume = Half});
    ASSERT_TRUE(track);
    constexpr std::array samples{1.0F, 1.0F, 1.0F, 1.0F};
    const auto sound = Sound::fromSamples(samples, Sound::SampleRate);
    ASSERT_TRUE(sound);
    const auto effect = mixer.play(*sound, Half);
    ASSERT_TRUE(effect);
    ASSERT_TRUE(mixer.setMusicVolume(Half));
    ASSERT_TRUE(mixer.setEffectsVolume(Half));
    std::array<Frame, 1> output{};
    mixer.mix(output);
    EXPECT_EQ(output.front(), (Frame{0.375F, 0.125F}));
    ASSERT_TRUE(mixer.setEffectsVolume(0));
    mixer.mix(output);
    EXPECT_EQ(output.front(), (Frame{0.0625F, 0}));
    ASSERT_TRUE(mixer.setMusicVolume(0));
    ASSERT_TRUE(mixer.setEffectsVolume(1));
    mixer.mix(output);
    EXPECT_EQ(output.front(), (Frame{Half, Half}));
    ASSERT_TRUE(mixer.setMusicVolume(1));
    ASSERT_TRUE(effect->setVolume(1));
    mixer.mix(output);
    EXPECT_EQ(output.front(), (Frame{1, 0.75F}));
}

UNIT_TEST_F(Music, OnlySuccessfulReplacementStopsThePreviousTrack)
{
    Mixer mixer;
    const auto first = mixer.playMusic(path(), {.loop = true});
    ASSERT_TRUE(first);
    const auto missing = mixer.playMusic(path().parent_path() / "missing.wav");
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, fungl::ErrorCode::SoundLoadFailed);
    auto invalid = path();
    invalid += std::filesystem::path::value_type{};
    invalid += "extra";
    const auto failed = mixer.playMusic(invalid);
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, fungl::ErrorCode::SoundLoadFailed);
    EXPECT_FALSE(std::empty(failed.error().message));
    const auto badVolume = mixer.playMusic(path(), {.volume = -1});
    ASSERT_FALSE(badVolume);
    EXPECT_EQ(badVolume.error().code, fungl::ErrorCode::InvalidOperation);
    EXPECT_TRUE(first->playing());
    const auto second = mixer.playMusic(path());
    ASSERT_TRUE(second);
    EXPECT_FALSE(first->playing());
    mixer.stopEffects();
    EXPECT_TRUE(second->playing());
    mixer.stopAll();
    EXPECT_FALSE(second->playing());
}

#ifndef __EMSCRIPTEN__
UNIT_TEST_F(Music, DummyDeviceKeepsMusicAcrossMovesAndEndsPausedTracksOnShutdown)
{
    ASSERT_TRUE(SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE));
    std::optional<Playback> survivor;
    Mixer offline;

    {
        auto opened = fungl::audio::AudioDevice::create();
        SDL_ResetHint(SDL_HINT_AUDIO_DRIVER);
        ASSERT_TRUE(opened) << opened.error().message;
        ASSERT_TRUE(offline.playMusic(path(), {.loop = true}));
        const auto track = opened->playMusic(path(), {.loop = true});
        ASSERT_TRUE(track) << track.error().message;
        auto device = std::move(*opened);
        ASSERT_TRUE(device.updateMusic());
        ASSERT_TRUE(device.setMusicVolume(Half));
        ASSERT_TRUE(device.setEffectsVolume(0));
        device.stopEffects();
        EXPECT_TRUE(track->playing());
        track->pause();
        EXPECT_TRUE(track->paused());
        survivor = *track;
    }

    survivor->resume();
    EXPECT_FALSE(survivor->playing());
    EXPECT_FALSE(survivor->paused());

    // Closing the device must not destroy an unrelated mixer's converter.
    std::vector<Frame> drain(Sound::SampleRate);
    offline.mix(drain);
    ASSERT_TRUE(offline.updateMusic());
    std::array<Frame, 1> next{};
    offline.mix(next);
    EXPECT_NE(next.front(), Frame{});
    offline.stopAll();
    EXPECT_EQ(SDL_WasInit(SDL_INIT_AUDIO), 0U);
}
#endif
