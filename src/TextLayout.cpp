module;

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

module fungl;

import std;
import :bitmap_font;
import :prepared_text;
import :sdl_deleter;
import :sdl_error;
import :text_lines;

namespace fungl::detail
{
    namespace
    {
        [[nodiscard]] auto Align(int space, TextAlignment alignment) -> int
        {
            switch (alignment)
            {
                case TextAlignment::Right:
                    return space;
                case TextAlignment::Center:
                    return space / 2;
                default:
                    return 0;
            }
        }

        struct Carets
        {
            std::vector<int> stops{0};
            int top{};
        };

        [[nodiscard]] auto FixedStops(std::string_view content, int advance) -> Carets
        {
            Carets result;
            const auto* next = std::data(content);
            auto remaining = std::size(content);

            while (remaining != 0)
            {
                std::ignore = SDL_StepUTF8(&next, &remaining);
                result.stops.push_back(result.stops.back() + advance);
            }

            return result;
        }

        // Walk the shaped line once. Measuring each prefix would lose kerning
        // across the caret and take quadratic time on a long line.
        [[nodiscard]] auto FontStops(TTF_Font* font, std::string_view content, int width) -> std::expected<Carets, Error>
        {
            if (width == 0)
            {
                return FixedStops(content, 0);
            }

            if (!std::in_range<int>(std::size(content)))
            {
                return TextTooLarge();
            }

            const std::unique_ptr<TTF_Text, SDLDeleter<TTF_DestroyText>> text{TTF_CreateText(nullptr, font, std::data(content), std::size(content))};
            TTF_SubString cluster{};

            // The first glyph can start after a byte-order mark. Ask for the start
            // of the laid-out text instead of assuming byte zero has a glyph.
            if (!text || !TTF_SetTextWrapWhitespaceVisible(text.get(), true) || !TTF_GetTextSubString(text.get(), -1, &cluster))
            {
                return SDLError(ErrorCode::TextRenderingFailed, "Get font caret positions");
            }

            // SDL moves the baseline down to fit ink that extends above the ascent.
            Carets result;
            result.top = cluster.rect.y;
            const auto* next = std::data(content);
            auto remaining = std::size(content);

            while (remaining != 0)
            {
                std::ignore = SDL_StepUTF8(&next, &remaining);
                const auto offset = std::size(content) - remaining;

                while (remaining != 0 && std::cmp_less(cluster.offset, offset))
                {
                    TTF_SubString following{};

                    if (!TTF_GetNextTextSubString(text.get(), &cluster, &following) || following.cluster_index <= cluster.cluster_index)
                    {
                        return SDLError(ErrorCode::TextRenderingFailed, "TTF_GetNextTextSubString");
                    }

                    cluster = following;
                }

                const bool startsGlyph = cluster.cluster_index > 0 && std::cmp_equal(cluster.offset, offset);
                const int x = startsGlyph ? std::clamp(cluster.rect.x, result.stops.back(), width) : result.stops.back();
                result.stops.push_back(remaining == 0 ? width : x);
            }

            return result;
        }
    }

    auto PreparedText::measure(TTF_Font* font, const PreparedText* previous) -> std::expected<void, Error>
    {
        // A reused mask may have moved to another row or acquired a different alignment.
        std::unordered_map<std::string_view, const Line*> cached;

        if (font != nullptr && previous != nullptr
            && (std::size(previous->lines) > 1 || options != previous->options || source.find_first_of("\r\n") != std::string::npos))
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

            const auto measured = font != nullptr ? MeasureLine(font, content) : MeasureBitmap(content);

            if (!measured)
            {
                return measured;
            }

            line.content = content;
            line.top = top;
            line.rect = {.width = measured->width, .height = measured->height};
            return measured;
        };
        auto bounds = LayoutLines(source, font, options, append);

        if (!bounds)
        {
            return std::unexpected{std::move(bounds.error())};
        }

        size = *bounds;

        for (auto& line : lines)
        {
            line.left = Align(size.width - line.rect.width, options.alignment);
        }

        return {};
    }

    auto PreparedText::snapshot(TTF_Font* font, Point origin, int scale) const -> std::expected<TextLayout, Error>
    {
        const int advance = LineAdvance(font);
        const int ascent = font != nullptr ? TTF_GetFontAscent(font) : BitmapFont::Height;
        const int limit = std::numeric_limits<int>::max() / scale;

        if (advance <= 0 || advance > limit || size.width > limit || size.height > limit)
        {
            return TextTooLarge();
        }

        TextLayout result;
        result.size_ = {.width = size.width * scale, .height = size.height * scale};
        result.advance_ = advance * scale;
        result.lines_.reserve(std::size(lines));
        result.stops_.reserve(std::size(lines));
        std::size_t offset{};
        std::size_t end{};

        for (const auto& line : lines)
        {
            auto carets = font != nullptr ? FontStops(font, line.content, line.rect.width) : FixedStops(line.content, BitmapFont::Advance);

            if (!carets)
            {
                return std::unexpected{std::move(carets.error())};
            }

            if (carets->stops.back() > limit || line.rect.height > limit)
            {
                return TextTooLarge();
            }

            for (auto& x : carets->stops)
            {
                x *= scale;
            }

            // The gap between slices contains only CR and LF, each one code point.
            const auto start = static_cast<std::size_t>(std::data(line.content) - std::data(source));
            offset += start - end;
            const auto length = std::size(carets->stops) - 1;
            const Point position{.x = origin.x + static_cast<float>(line.left * scale), .y = origin.y + static_cast<float>(line.top * scale)};
            result.lines_.push_back({.start = offset,
                                     .length = length,
                                     .position = position,
                                     .size = {.width = line.rect.width * scale, .height = line.rect.height * scale},
                                     .baseline = position.y + (static_cast<float>(ascent + carets->top) * static_cast<float>(scale))});
            result.stops_.push_back(std::move(carets->stops));
            offset += length;
            end = start + std::size(line.content);
        }

        return result;
    }
}
