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
            return measure(bytes(utf8));
        }

    private:
        friend class Text;
        struct Face;

        [[nodiscard]] static auto bytes(std::u8string_view utf8) noexcept -> std::string_view
        {
            return {reinterpret_cast<const char*>(std::data(utf8)), std::size(utf8)};
        }

        explicit Font(std::unique_ptr<Face> face) noexcept;
        [[nodiscard]] static auto fromStream(std::unique_ptr<Face> face, float size) -> std::expected<Font, Error>;
        [[nodiscard]] auto prepare(std::string_view utf8) const -> std::expected<std::string, Error>;

        std::unique_ptr<Face> face_;
    };
}
