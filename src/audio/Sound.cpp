module;

#include <SDL3/SDL.h>

module fungl.audio;

import std;
import fungl;

extern "C++" namespace fungl::audio
{
    namespace
    {
        [[nodiscard]] auto LoadFailure(std::string message) -> std::unexpected<Error>
        {
            return std::unexpected{Error{.code = ErrorCode::SoundLoadFailed, .message = std::move(message)}};
        }
    }

    struct Sound::Source
    {
        SDL_AudioSpec format;
        const void* data;
        std::size_t bytes;
    };

    Sound::Sound(std::shared_ptr<const float> samples, std::size_t count) noexcept : samples_{std::move(samples)}, count_{count}
    {
    }

    auto Sound::samples() const noexcept -> std::span<const float>
    {
        return {samples_.get(), samples_ ? count_ : 0};
    }

    auto Sound::create(const std::filesystem::path& path) -> std::expected<Sound, Error>
    {
        if (std::empty(path) || path.native().contains(std::filesystem::path::value_type{}))
        {
            return LoadFailure("Invalid sound path");
        }

        std::ifstream file{path, std::ios::binary | std::ios::ate};
        const std::streamoff size = file.tellg();

        if (size <= 0 || !std::in_range<int>(size))
        {
            return LoadFailure("Cannot open sound file or invalid file size");
        }

        std::string bytes(static_cast<std::size_t>(size), '\0');

        if (!file.seekg(0).read(std::data(bytes), size))
        {
            return LoadFailure("Cannot read sound file");
        }

        return create(std::as_bytes(std::span{bytes}));
    }

    auto Sound::create(std::span<const std::byte> encoded) -> std::expected<Sound, Error>
    {
        if (std::empty(encoded))
        {
            return LoadFailure("WAV data is empty");
        }

        const std::unique_ptr<SDL_IOStream, decltype(&SDL_CloseIO)> stream{SDL_IOFromConstMem(std::data(encoded), std::size(encoded)), SDL_CloseIO};

        if (!stream)
        {
            return LoadFailure(SDL_GetError());
        }

        SDL_AudioSpec format{};
        Uint8* data{};
        Uint32 bytes{};

        if (!SDL_LoadWAV_IO(stream.get(), false, &format, &data, &bytes))
        {
            return LoadFailure(SDL_GetError());
        }

        const std::unique_ptr<Uint8, decltype(&SDL_free)> wav{data, SDL_free};
        return convert({.format = format, .data = wav.get(), .bytes = bytes});
    }

    auto Sound::fromSamples(std::span<const float> mono, int sampleRate) -> std::expected<Sound, Error>
    {
        if (!std::ranges::all_of(mono, [](float sample) { return sample >= -1.0F && sample <= 1.0F; }))
        {
            return LoadFailure("Mono samples must be in the range [-1, 1]");
        }

        return convert({.format = {.format = SDL_AUDIO_F32, .channels = 1, .freq = sampleRate}, .data = std::data(mono), .bytes = mono.size_bytes()});
    }

    auto Sound::convert(Source source) -> std::expected<Sound, Error>
    {
        constexpr SDL_AudioSpec stereo{.format = SDL_AUDIO_F32, .channels = 2, .freq = SampleRate};

        if (source.format.freq <= 0 || source.bytes == 0 || !std::in_range<int>(source.bytes))
        {
            return LoadFailure("Invalid sample rate or sound length");
        }

        Uint8* data{};
        int bytes{};

        if (!SDL_ConvertAudioSamples(&source.format, static_cast<const Uint8*>(source.data), static_cast<int>(source.bytes), &stereo, &data, &bytes))
        {
            return LoadFailure(SDL_GetError());
        }

        std::shared_ptr<void> converted{data, SDL_free};
        constexpr int frameBytes = 2 * sizeof(float);

        if (bytes <= 0 || bytes % frameBytes != 0)
        {
            return LoadFailure("Sound must contain complete stereo frames");
        }

        // SDL allocated native float PCM. Share that allocation across playbacks.
        Sound sound{std::static_pointer_cast<const float>(std::move(converted)), static_cast<std::size_t>(bytes) / sizeof(float)};

        if (!std::ranges::all_of(sound.samples(), [](float sample) { return std::isfinite(sample); }))
        {
            return LoadFailure("Sound contains non-finite samples");
        }

        return sound;
    }
}
