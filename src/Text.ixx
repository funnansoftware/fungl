export module fungl:text;

import std;
import :color;
import :draw_list;
import :error;
import :font;
import :point;
import :size;
export import :text_mask;

export namespace fungl
{
    class Text
    {
    public:
        // Match Sprite's writable drawing properties while keeping the text mask private.
        // NOLINTNEXTLINE(cppcoreguidelines-non-private-member-variables-in-classes,misc-non-private-member-variables-in-classes)
        Point position{};
        // NOLINTNEXTLINE(cppcoreguidelines-non-private-member-variables-in-classes,misc-non-private-member-variables-in-classes)
        Color color{.r = 1.0F, .g = 1.0F, .b = 1.0F};

        [[nodiscard]] static auto create(const Font& font, std::string_view utf8) -> std::expected<Text, Error>;

        [[nodiscard]] static auto create(const Font& font, std::u8string_view utf8) -> std::expected<Text, Error>
        {
            return fromBytes(font, std::as_bytes(std::span{utf8}));
        }

        [[nodiscard]] auto size() const noexcept -> Size
        {
            return mask_ ? mask_->size : Size{};
        }

        auto draw(DrawList& list) const -> void
        {
            if (!mask_ || std::empty(mask_->pixels))
            {
                return;
            }

            const auto [width, height] = mask_->size;
            list.drawQuad(DrawList::makeQuad(position, mask_->size, color, {.x = 0, .y = 0, .width = width, .height = height}), mask_);
        }

    private:
        [[nodiscard]] static auto fromBytes(const Font& font, std::span<const std::byte> utf8) -> std::expected<Text, Error>;

        explicit Text(std::shared_ptr<const detail::TextMask> mask) noexcept : mask_{std::move(mask)}
        {
        }

        std::shared_ptr<const detail::TextMask> mask_;
    };
}
