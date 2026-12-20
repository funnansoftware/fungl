export module fungl:text;

import std;
import :color;
import :draw_list;
import :error;
import :font;
import :point;
import :rectangle;
import :size;
import :text_mask;

export namespace fungl
{
    class Text
    {
    public:
        Point position{};
        Color color{1.0f, 1.0f, 1.0f};

        [[nodiscard]] static auto create(const Font& font, std::string_view utf8) -> std::expected<Text, Error>;

        [[nodiscard]] static auto create(const Font& font, std::u8string_view utf8) -> std::expected<Text, Error>
        {
            return create(font, Font::bytes(utf8));
        }

        [[nodiscard]] auto getSize() const noexcept -> Size
        {
            return mask_ ? mask_->size : Size{};
        }

        auto draw(DrawList& list) const -> void
        {
            if (!mask_ || std::empty(mask_->pixels))
            {
                return;
            }

            const auto first = std::size(list.triangles_);
            list.draw(Rectangle{.position = position, .size = mask_->size, .color = color});
            list.text_.push_back({first, mask_});
        }

    private:
        explicit Text(std::shared_ptr<const detail::TextMask> mask) noexcept : mask_{std::move(mask)}
        {
        }

        std::shared_ptr<const detail::TextMask> mask_;
    };
}
