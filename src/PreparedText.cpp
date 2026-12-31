module;

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

module fungl:prepared_text;

import std;
import :error;
import :size;
import :point;
import :text_layout;
import :text_layout_options;
import :text_mask;
import :texture_rect;

namespace fungl::detail
{
    struct PreparedText
    {
        struct Glyph
        {
            int x{};
            int y{};
            char character{};
        };

        struct Line
        {
            std::string_view content;
            int left{};
            int top{};
            Size size{}; // Logical extent before Text::scale.
            TextureRect rect{};
            std::shared_ptr<const TextMask> mask;
            bool visible{};
        };

        // The line views always point into this layout's own immutable source.
        std::string source;
        TextLayoutOptions options;
        float rasterScale{1.0F};
        Size size{};
        std::vector<Glyph> glyphs;
        std::vector<Line> lines;

        PreparedText(std::string_view text, TextLayoutOptions settings, float density = 1.0F) : source{text}, options{settings}, rasterScale{density}
        {
        }

        ~PreparedText() = default;
        PreparedText(const PreparedText&) = delete;
        PreparedText(PreparedText&&) = delete;
        auto operator=(const PreparedText&) -> PreparedText& = delete;
        auto operator=(PreparedText&&) -> PreparedText& = delete;

        [[nodiscard]] auto measure(TTF_Font* font, const PreparedText* previous = nullptr) -> std::expected<void, Error>;
        [[nodiscard]] auto snapshot(TTF_Font* font, Point origin, int scale) const -> std::expected<TextLayout, Error>;
        [[nodiscard]] auto rasterize(TTF_Font* font) -> std::expected<void, Error>;

    private:
        auto loadBitmap() -> void;
        [[nodiscard]] auto measureMasks(TTF_Font* font) -> std::expected<void, Error>;
        [[nodiscard]] static auto renderLine(TTF_Font* font, Line& line, TextMask& mask) -> std::expected<void, Error>;
    };
}
