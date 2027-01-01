export module fungl:text;

import std;
import :color;
import :draw_list;
import :error;
import :font;
import :point;
import :size;

namespace fungl::detail
{
    struct PreparedText;
}

export namespace fungl
{
    class Text
    {
    public:
        // Match Sprite's writable properties while keeping prepared data private.
        // NOLINTBEGIN(cppcoreguidelines-non-private-member-variables-in-classes,misc-non-private-member-variables-in-classes)
        std::string text;
        Point position{};
        Color color{.r = 1.0F, .g = 1.0F, .b = 1.0F};
        int scale{1};
        // Mask texels per unscaled font unit. The built-in bitmap atlas stays fixed.
        float rasterScale{1.0F};
        TextLayoutOptions layoutOptions{};
        // NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes,misc-non-private-member-variables-in-classes)

        Text() = default;

        explicit Text(const Font& font) noexcept : face_{font.face_}
        {
        }

        [[nodiscard]] static auto create(const Font& font, std::string_view utf8) -> std::expected<Text, Error>;

        [[nodiscard]] static auto create(const Font& font, std::u8string_view utf8) -> std::expected<Text, Error>
        {
            return fromBytes(font, std::as_bytes(std::span{utf8}));
        }

        // Measure at the original font size without preparing a mask or replacing the cached drawing.
        [[nodiscard]] auto measure(std::string_view utf8) const -> std::expected<Size, Error>;
        [[nodiscard]] auto prepare() const -> std::expected<void, Error>;
        [[nodiscard]] auto size() const -> std::expected<Size, Error>;
        [[nodiscard]] auto layout() const -> std::expected<TextLayout, Error>;
        auto draw(DrawList& list) const -> void;

    private:
        [[nodiscard]] static auto fromBytes(const Font& font, std::span<const std::byte> utf8) -> std::expected<Text, Error>;

        // No font selects the bitmap atlas. An explicitly supplied moved-from font is an error.
        std::optional<std::shared_ptr<Font::Face>> face_;
        mutable std::shared_ptr<const detail::PreparedText> layout_;
    };
}
