module;

#include <SDL3/SDL.h>

#define DR_WAV_IMPLEMENTATION
#define DRWAV_API static inline
#define DRWAV_PRIVATE static
#include <dr_wav.h>

module fungl.audio:music_stream;

import std;
import fungl;
import :sound;

namespace fungl::audio::detail
{
    // The application thread owns the file, sample-rate converter and write
    // cursor. Only the mixer advances the read cursor. Publish complete frames
    // before the other thread can read them or reuse their storage.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    class MusicStream
    {
        using Frame = std::array<float, 2>;
        static constexpr std::size_t Capacity = 16384;
        static constexpr std::size_t BlockSize = 1024;
        static constexpr unsigned MaxChannels = 8;
        static_assert(sizeof(Frame) == 2 * sizeof(float));

    public:
        MusicStream() = default;
        MusicStream(const MusicStream&) = delete;
        MusicStream(MusicStream&&) = delete;
        auto operator=(const MusicStream&) -> MusicStream& = delete;
        auto operator=(MusicStream&&) -> MusicStream& = delete;

        ~MusicStream()
        {
            close();
        }

        [[nodiscard]] auto open(const std::filesystem::path& path, bool loop) -> std::expected<void, Error>
        {
            if (std::empty(path) || path.native().contains(std::filesystem::path::value_type{}))
            {
                return failure("Invalid music path");
            }

#ifdef _WIN32
            open_ = drwav_init_file_w(&file_, path.c_str(), nullptr) != 0;
#else
            open_ = drwav_init_file(&file_, path.c_str(), nullptr) != 0;
#endif

            if (!open_ || file_.totalPCMFrameCount == 0)
            {
                return failure("Cannot open music file or WAV has no frames");
            }

            // Limit the resampling ratio and scratch space even for malformed headers.
            constexpr unsigned minRate = 8000;
            constexpr unsigned maxRate = 384000;

            if (file_.channels == 0 || file_.channels > MaxChannels || file_.sampleRate < minRate || file_.sampleRate > maxRate)
            {
                return failure("Unsupported WAV channel count or sample rate");
            }

            const SDL_AudioSpec source{
                .format = SDL_AUDIO_F32, .channels = static_cast<int>(file_.channels), .freq = static_cast<int>(file_.sampleRate)};
            constexpr SDL_AudioSpec stereo{.format = SDL_AUDIO_F32, .channels = 2, .freq = Sound::SampleRate};
            converter_.reset(SDL_CreateAudioStream(&source, &stereo));

            // An offline mixer can outlive the last playback or capture device.
            // It owns this unbound converter even when SDL shuts down audio.
            if (!converter_
                || !SDL_SetBooleanProperty(SDL_GetAudioStreamProperties(converter_.get()), SDL_PROP_AUDIOSTREAM_AUTO_CLEANUP_BOOLEAN, false))
            {
                return failure(SDL_GetError());
            }

            loop_ = loop;
            return refill();
        }

        auto close() noexcept -> void
        {
            if (open_)
            {
                std::ignore = drwav_uninit(&file_);
                open_ = false;
                converter_.reset();
            }
        }

        [[nodiscard]] auto refill() -> std::expected<void, Error>
        {
            if (!open_)
            {
                return {};
            }

            // Take one snapshot to bound the work, even if the device is draining
            // the queue while we decode. Never wait for the consumer.
            auto free = Capacity - ready_.load();

            while (free != 0)
            {
                auto destination = std::span{frames_}.subspan(write_, std::min(free, Capacity - write_));
                const int bytes = SDL_GetAudioStreamData(converter_.get(), std::data(destination), static_cast<int>(destination.size_bytes()));

                if (bytes < 0)
                {
                    return failure(SDL_GetError());
                }

                if (bytes == 0)
                {
                    if (flushed_)
                    {
                        break;
                    }

                    if (auto result = feed(); !result)
                    {
                        return result;
                    }

                    continue;
                }

                const auto count = static_cast<std::size_t>(bytes) / sizeof(Frame);

                for (const auto& frame : destination.first(count))
                {
                    if (!std::isfinite(frame[0]) || !std::isfinite(frame[1]))
                    {
                        return failure("Music contains non-finite samples");
                    }
                }

                write_ = (write_ + count) % Capacity;
                free -= count;
                ready_.fetch_add(count);
            }

            // Also detect an exact fit, when the final frame filled the queue.
            if (flushed_)
            {
                const int remaining = SDL_GetAudioStreamAvailable(converter_.get());

                if (remaining < 0)
                {
                    return failure(SDL_GetError());
                }

                if (remaining == 0)
                {
                    finished_.store(true);
                    close();
                }
            }

            return {};
        }

        // A temporary underrun contributes silence without advancing the song.
        // A drained, flushed stream has reached its natural end.
        [[nodiscard]] auto mix(std::span<Frame> output, float volume) noexcept -> bool
        {
            const bool finished = finished_.load();
            const auto available = ready_.load();
            const auto count = std::min(available, std::size(output));

            for (auto& frame : output.first(count))
            {
                const auto& input = frames_[read_];
                frame[0] += input[0] * volume;
                frame[1] += input[1] * volume;
                read_ = (read_ + 1) % Capacity;
            }

            ready_.fetch_sub(count);
            return finished && available == count;
        }

    private:
        [[nodiscard]] static auto failure(std::string message) -> std::unexpected<Error>
        {
            return std::unexpected{Error{.code = ErrorCode::SoundLoadFailed, .message = std::move(message)}};
        }

        [[nodiscard]] auto feed() -> std::expected<void, Error>
        {
            // Keep one continuous resampler across loop boundaries. Flushing on a
            // rewind would pad each pass with silence and reset the filter phase.
            if (file_.readCursorInPCMFrames == file_.totalPCMFrameCount && drwav_seek_to_pcm_frame(&file_, 0) == 0)
            {
                return failure("Cannot rewind music file");
            }

            const auto left = file_.totalPCMFrameCount - file_.readCursorInPCMFrames;
            const auto requested = std::min<drwav_uint64>(BlockSize, left);

            if (requested == 0 || drwav_read_pcm_frames_f32(&file_, requested, std::data(block_)) != requested)
            {
                return failure("Cannot read music file");
            }

            const auto length = static_cast<std::size_t>(requested) * file_.channels;
            auto samples = length;

            // Tile whole passes of very short loops instead of seeking per frame.
            if (loop_ && requested == file_.totalPCMFrameCount)
            {
                while (samples + length <= BlockSize * file_.channels)
                {
                    std::ranges::copy(std::span{block_}.first(length), std::span{block_}.subspan(samples).begin());
                    samples += length;
                }
            }

            if (!SDL_PutAudioStreamData(converter_.get(), std::data(block_), static_cast<int>(samples * sizeof(float))))
            {
                return failure(SDL_GetError());
            }

            if (!loop_ && requested == left)
            {
                if (!SDL_FlushAudioStream(converter_.get()))
                {
                    return failure(SDL_GetError());
                }

                flushed_ = true;
            }

            return {};
        }

        drwav file_{};
        bool open_{};
        bool loop_{};
        bool flushed_{};
        std::unique_ptr<SDL_AudioStream, decltype(&SDL_DestroyAudioStream)> converter_{nullptr, SDL_DestroyAudioStream};
        std::array<float, BlockSize * MaxChannels> block_{};
        std::array<Frame, Capacity> frames_{};
        std::size_t write_{};
        std::size_t read_{};
        std::atomic<std::size_t> ready_{0};
        std::atomic<bool> finished_{false};
    };
}
