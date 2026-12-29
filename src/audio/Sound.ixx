export module fungl.audio:sound;

import std;
import fungl;

export extern "C++" namespace fungl::audio
{
    class Sound
    {
    public:
        static constexpr int SampleRate = 48000;

        [[nodiscard]] static auto create(const std::filesystem::path& path) -> std::expected<Sound, Error>;
        [[nodiscard]] static auto create(std::span<const std::byte> encoded) -> std::expected<Sound, Error>;
        [[nodiscard]] static auto fromSamples(std::span<const float> mono, int sampleRate) -> std::expected<Sound, Error>;

        // Interleaved left and right samples at SampleRate. Copies share immutable storage.
        [[nodiscard]] auto samples() const noexcept -> std::span<const float>;

    private:
        struct Source;

        Sound(std::shared_ptr<const float> samples, std::size_t count) noexcept;
        [[nodiscard]] static auto convert(Source source) -> std::expected<Sound, Error>;

        std::shared_ptr<const float> samples_;
        std::size_t count_;
    };
}
