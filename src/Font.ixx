export module fungl:font;

import std;
import :error;
import :size;
export import :text_layout;
export import :text_layout_options;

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

        [[nodiscard]] auto size() const noexcept -> float;
        [[nodiscard]] auto measure(std::string_view utf8, TextLayoutOptions options = {}) const -> std::expected<Size, Error>;

        [[nodiscard]] auto measure(std::u8string_view utf8, TextLayoutOptions options = {}) const -> std::expected<Size, Error>
        {
            return measureBytes(std::as_bytes(std::span{utf8}), options);
        }

        [[nodiscard]] auto layout(std::string_view utf8, TextLayoutOptions options = {}) const -> std::expected<TextLayout, Error>;

        [[nodiscard]] auto layout(std::u8string_view utf8, TextLayoutOptions options = {}) const -> std::expected<TextLayout, Error>
        {
            return layoutBytes(std::as_bytes(std::span{utf8}), options);
        }

    private:
        friend class Text;
        struct Face;

        explicit Font(std::shared_ptr<Face> face) noexcept;
        [[nodiscard]] static auto fromStream(std::shared_ptr<Face> face, float size) -> std::expected<Font, Error>;
        [[nodiscard]] auto measureBytes(std::span<const std::byte> utf8, TextLayoutOptions options) const -> std::expected<Size, Error>;
        [[nodiscard]] auto layoutBytes(std::span<const std::byte> utf8, TextLayoutOptions options) const -> std::expected<TextLayout, Error>;

        // A Text keeps its original face alive for later edits.
        std::shared_ptr<Face> face_;
    };
}
