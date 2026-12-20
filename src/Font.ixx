export module fungl:font;

import std;
import :error;
import :size;

export namespace fungl
{
    class Font
    {
    public:
        [[nodiscard]] static auto create(const std::filesystem::path& path, float size) -> std::expected<Font, Error>;
        [[nodiscard]] static auto create(std::span<const std::byte> data, float size) -> std::expected<Font, Error>;

        ~Font();
        Font(const Font&) = delete;
        Font(Font&&) noexcept;
        auto operator=(const Font&) -> Font& = delete;
        auto operator=(Font&&) noexcept -> Font&;

        [[nodiscard]] auto measure(std::string_view utf8) const -> std::expected<Size, Error>;

        [[nodiscard]] auto measure(std::u8string_view utf8) const -> std::expected<Size, Error>
        {
            return measureBytes(std::as_bytes(std::span{utf8}));
        }

    private:
        friend class Text;
        struct Face;

        explicit Font(std::unique_ptr<Face> face) noexcept;
        [[nodiscard]] static auto fromStream(std::unique_ptr<Face> face, float size) -> std::expected<Font, Error>;
        [[nodiscard]] auto prepare(std::span<const std::byte> utf8) const -> std::expected<std::string, Error>;
        [[nodiscard]] auto measureBytes(std::span<const std::byte> utf8) const -> std::expected<Size, Error>;

        std::unique_ptr<Face> face_;
    };
}
