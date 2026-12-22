module;

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

module fungl:text_layout;

import std;
import :error;
import :size;
import :text;
import :text_mask;
import :texture_rect;

namespace fungl::detail
{
    struct TextLayout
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
            int top{};
            TextureRect rect{};
            std::shared_ptr<const TextMask> mask;
            bool visible{};
        };

        // The line views always point into this layout's own immutable source.
        std::string source;
        Size size{};
        std::vector<Glyph> glyphs;
        std::vector<Line> lines;

        explicit TextLayout(std::string_view text) : source{text}
        {
        }

        ~TextLayout() = default;
        TextLayout(const TextLayout&) = delete;
        TextLayout(TextLayout&&) = delete;
        auto operator=(const TextLayout&) -> TextLayout& = delete;
        auto operator=(TextLayout&&) -> TextLayout& = delete;

        [[nodiscard]] auto loadBitmap() -> std::expected<void, Error>;
        [[nodiscard]] auto load(TTF_Font* font, const TextLayout* previous) -> std::expected<void, Error>;

    private:
        [[nodiscard]] auto rasterize(TTF_Font* font) -> std::expected<void, Error>;
        [[nodiscard]] static auto renderLine(TTF_Font* font, Line& line, TextMask& mask) -> std::expected<void, Error>;
    };
}
