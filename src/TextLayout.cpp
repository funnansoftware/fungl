module;

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

module fungl:text_layout;

import std;
import :bitmap_font;
import :error;
import :sdl_error;
import :size;
import :text;
import :text_lines;
import :text_mask;
import :texture_rect;
import :texture_upload;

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

        [[nodiscard]] auto loadBitmap() -> std::expected<void, Error>
        {
            const auto append = [this](std::string_view line, int top) -> std::expected<Size, Error>
            {
                const auto* next = std::data(line);
                auto remaining = std::size(line);
                int left{};

                while (remaining != 0)
                {
                    if (left > std::numeric_limits<int>::max() - BitmapFont::Advance)
                    {
                        return TextTooLarge();
                    }

                    const auto code = SDL_StepUTF8(&next, &remaining);

                    if (code != ' ')
                    {
                        const char character = code <= '~' ? static_cast<char>(code) : '?';
                        glyphs.push_back({.x = left, .y = top, .character = character});
                    }

                    left += BitmapFont::Advance;
                }

                constexpr int gap = BitmapFont::Advance - BitmapFont::Width;
                return Size{.width = left == 0 ? 0 : left - gap, .height = BitmapFont::Height};
            };
            auto bounds = LayoutLines(source, BitmapFont::LineSkip, append);

            if (!bounds)
            {
                return std::unexpected{std::move(bounds.error())};
            }

            size = *bounds;
            return {};
        }

        [[nodiscard]] auto load(TTF_Font* font, const TextLayout* previous) -> std::expected<void, Error>
        {
            // Index by content so insertions, deletions and scrolling can move an existing row.
            std::unordered_map<std::string_view, const Line*> cached;

            if (previous != nullptr && (std::size(previous->lines) > 1 || source.find_first_of("\r\n") != std::string::npos))
            {
                cached.reserve(std::size(previous->lines));

                for (const auto& line : previous->lines)
                {
                    cached.try_emplace(line.content, &line);
                }
            }

            const auto append = [&](std::string_view content, int top) -> std::expected<Size, Error>
            {
                auto& line = lines.emplace_back();

                if (const auto found = cached.find(content); found != std::end(cached))
                {
                    line = *found->second;
                    line.content = content;
                    line.top = top;
                    return Size{.width = line.rect.width, .height = line.rect.height};
                }

                auto measured = MeasureLine(font, content);

                if (!measured)
                {
                    return measured;
                }

                if (measured->width > MaxTextureDimension || measured->height > MaxTextureDimension)
                {
                    return TextTooLarge();
                }

                line.content = content;
                line.top = top;
                line.rect = {.width = measured->width, .height = measured->height};
                return measured;
            };
            auto bounds = LayoutLines(source, TTF_GetFontLineSkip(font), append);

            if (!bounds)
            {
                return std::unexpected{std::move(bounds.error())};
            }

            size = *bounds;
            return rasterize(font);
        }

    private:
        // Pack adjacent changes into one upload. Each line keeps a separate source rectangle so
        // editing a single line later never requires rasterizing the rest of the group again.
        [[nodiscard]] auto rasterize(TTF_Font* font) -> std::expected<void, Error>
        {
            constexpr std::size_t groupLimit = 8;
            std::span pending{lines};

            while (!std::empty(pending))
            {
                const auto& first = pending.front();

                if (first.mask || first.rect.width == 0)
                {
                    pending = pending.subspan(1);
                    continue;
                }

                Size extent{.width = first.rect.width, .height = first.rect.height};
                std::size_t count = 1;

                // A transparent texel between rows keeps linear filtering within a line.
                while (count < std::min(groupLimit, std::size(pending)))
                {
                    auto& next = pending.subspan(count).front();

                    if (next.mask || next.rect.width == 0 || next.rect.height >= MaxTextureDimension - extent.height)
                    {
                        break;
                    }

                    next.rect.y = extent.height + 1;
                    extent.width = std::max(extent.width, next.rect.width);
                    extent.height = next.rect.y + next.rect.height;
                    ++count;
                }

                auto mask = std::make_shared<TextMask>();
                mask->size = extent;
                mask->pixels.resize(static_cast<std::size_t>(extent.width) * static_cast<std::size_t>(extent.height));

                for (auto& line : pending.first(count))
                {
                    if (auto result = renderLine(font, line, *mask); !result)
                    {
                        return result;
                    }

                    line.mask = mask;
                }

                pending = pending.subspan(count);
            }

            return {};
        }

        [[nodiscard]] static auto renderLine(TTF_Font* font, Line& line, TextMask& mask) -> std::expected<void, Error>
        {
            constexpr SDL_Color white{.r = 255, .g = 255, .b = 255, .a = 255};
            const std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface{
                TTF_RenderText_Blended(font, std::data(line.content), std::size(line.content), white), SDL_DestroySurface};

            if (!surface)
            {
                return SDLError(ErrorCode::TextRenderingFailed, "TTF_RenderText_Blended");
            }

            if (surface->w != line.rect.width || surface->h != line.rect.height)
            {
                return std::unexpected{Error{.code = ErrorCode::TextRenderingFailed, .message = "Rendered text dimensions differ from measurement"}};
            }

            const auto width = static_cast<std::size_t>(surface->w);
            const auto height = static_cast<std::size_t>(surface->h);
            const auto pitch = static_cast<std::size_t>(surface->pitch) / sizeof(Uint32);
            const auto stride = static_cast<std::size_t>(mask.size.width);
            const std::span pixels{static_cast<const Uint32*>(surface->pixels), pitch * height};
            const auto output = std::span{mask.pixels}.subspan(static_cast<std::size_t>(line.rect.y) * stride);

            for (std::size_t y = 0; y < height; ++y)
            {
                const auto row = pixels.subspan(y * pitch, width);
                const auto destination = output.subspan(y * stride, width);
                std::ranges::transform(row, std::begin(destination),
                                       [](Uint32 pixel)
                                       {
                                           constexpr int alphaShift = 24;
                                           return static_cast<std::uint8_t>(pixel >> alphaShift);
                                       });
                line.visible = line.visible || std::ranges::any_of(destination, [](auto alpha) { return alpha != 0; });
            }

            return {};
        }
    };
}
