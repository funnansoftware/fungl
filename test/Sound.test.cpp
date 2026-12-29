#include "Test.h"

import std;
import fungl;
import fungl.audio;

namespace
{
    using fungl::audio::Sound;
    using std::literals::operator""sv;

    // Two 48 kHz stereo frames, signed 16-bit little-endian PCM.
    constexpr auto Wave =
        "RIFF\x2c\0\0\0WAVEfmt \x10\0\0\0\x01\0\x02\0"
        "\x80\xbb\0\0\0\xee\x02\0\x04\0\x10\0"
        "data\x08\0\0\0\0\x40\0\xc0\0\x20\0\0"sv;
    constexpr std::array Stereo{0.5F, -0.5F, 0.25F, 0.0F};

    auto ExpectLoadFailure(const std::expected<Sound, fungl::Error>& sound) -> void
    {
        ASSERT_FALSE(sound);
        EXPECT_EQ(sound.error().code, fungl::ErrorCode::SoundLoadFailed);
        EXPECT_FALSE(std::empty(sound.error().message));
    }
}

UNIT_TEST(Sound, DecodesStereoAndSharesOwnedSamplesAcrossCopies)
{
    auto bytes = std::string{Wave};
    auto loaded = Sound::create(std::as_bytes(std::span{bytes}));
    ASSERT_TRUE(loaded) << loaded.error().message;
    std::ranges::fill(bytes, '\0');
    const auto copy = *loaded;
    const auto moved = std::move(*loaded);
    EXPECT_TRUE(std::empty(loaded->samples()));
    EXPECT_EQ(std::data(copy.samples()), std::data(moved.samples()));
    EXPECT_TRUE(std::ranges::equal(copy.samples(), Stereo));
}

UNIT_TEST(Sound, ConvertsMonoToTheMixerRateWithoutAnAudioDevice)
{
    constexpr std::array mono{0.25F, -0.5F};
    const auto sound = Sound::fromSamples(mono, Sound::SampleRate);
    ASSERT_TRUE(sound) << sound.error().message;
    EXPECT_TRUE(std::ranges::equal(sound->samples(), std::array{0.25F, 0.25F, -0.5F, -0.5F}));

    const auto resampled = Sound::fromSamples(mono, Sound::SampleRate / 2);
    ASSERT_TRUE(resampled) << resampled.error().message;
    EXPECT_EQ(std::size(resampled->samples()), 8U);
}

UNIT_TEST(Sound, RejectsInvalidWavAndMonoSamples)
{
    ExpectLoadFailure(Sound::create(std::span<const std::byte>{}));
    ExpectLoadFailure(Sound::create(std::as_bytes(std::span{Wave}).first(4)));
    ExpectLoadFailure(Sound::fromSamples({}, Sound::SampleRate));
    ExpectLoadFailure(Sound::fromSamples(Stereo, 0));

    for (const float invalid : {-1.1F, 1.1F, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
    {
        ExpectLoadFailure(Sound::fromSamples(std::array{invalid}, Sound::SampleRate));
    }
}

#ifndef __EMSCRIPTEN__
UNIT_TEST(Sound, ReadsUnicodePathsAndRejectsEmbeddedNulls)
{
    auto path = std::filesystem::temp_directory_path() / u8"F\u00FCngl-";
    path += std::to_string(std::random_device{}()) + ".wav";

    {
        std::ofstream file{path, std::ios::binary | std::ios::noreplace};
        ASSERT_TRUE(file);
        EXPECT_TRUE(file.write(std::data(Wave), static_cast<std::streamsize>(std::size(Wave))));
    }

    auto invalid = path;
    invalid += std::filesystem::path::value_type{};
    invalid += "extra";
    ExpectLoadFailure(Sound::create(invalid));
    const auto sound = Sound::create(path);
    EXPECT_TRUE(std::filesystem::remove(path));
    ASSERT_TRUE(sound) << sound.error().message;
    EXPECT_TRUE(std::ranges::equal(sound->samples(), Stereo));
    ExpectLoadFailure(Sound::create(path));
}
#endif
