module;

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

module fungl:text_lines;

import std;
import :bitmap_font;
import :error;
import :sdl_error;
import :size;
import :text_layout_options;

namespace fungl::detail
{
    [[nodiscard]] extern auto CopyUtf8(std::span<const std::byte> utf8) -> std::string
    {
        std::string result;
        result.resize_and_overwrite(std::size(utf8),
                                    [utf8](char* buffer, std::size_t size) noexcept
                                    {
                                        const auto destination = std::as_writable_bytes(std::span{buffer, size});
                                        std::ranges::copy(utf8, std::begin(destination));
                                        return size;
                                    });
        return result;
    }

    [[nodiscard]] extern auto TextTooLarge() -> std::unexpected<Error>
    {
        return std::unexpected{Error{.code = ErrorCode::TextRenderingFailed, .message = "Text dimensions are too large"}};
    }

    [[nodiscard]] extern auto MeasureLine(TTF_Font* font, std::string_view line) -> std::expected<Size, Error>
    {
        if (std::empty(line))
        {
            return Size{.height = TTF_GetFontHeight(font)};
        }

        Size size{};

        if (!TTF_GetStringSize(font, std::data(line), std::size(line), &size.width, &size.height))
        {
            return SDLError(ErrorCode::TextRenderingFailed, "TTF_GetStringSize");
        }

        return size;
    }

    [[nodiscard]] extern auto LineAdvance(TTF_Font* font) -> int
    {
        return font != nullptr ? TTF_GetFontLineSkip(font) : BitmapFont::LineSkip;
    }

    [[nodiscard]] extern auto MeasureBitmap(std::string_view text) -> std::expected<Size, Error>
    {
        const auto* next = std::data(text);
        auto remaining = std::size(text);
        int width{};

        while (remaining != 0)
        {
            if (width > std::numeric_limits<int>::max() - BitmapFont::Advance)
            {
                return TextTooLarge();
            }

            std::ignore = SDL_StepUTF8(&next, &remaining);
            width += BitmapFont::Advance;
        }

        constexpr int gap = BitmapFont::Advance - BitmapFont::Width;
        return Size{.width = width == 0 ? 0 : width - gap, .height = BitmapFont::Height};
    }

    namespace
    {
        [[nodiscard]] auto BitmapFit(std::string_view text, int width) -> std::size_t
        {
            const auto* next = std::data(text);
            auto remaining = std::size(text);

            while (remaining != 0 && width >= BitmapFont::Width)
            {
                std::ignore = SDL_StepUTF8(&next, &remaining);
                width -= BitmapFont::Advance;
            }

            return std::size(text) - remaining;
        }

        // SDL_ttf shapes the entire input before measuring a prefix. Grow the probe
        // geometrically so a long paragraph isn't shaped again for every short line.
        [[nodiscard]] auto FontFit(TTF_Font* font, std::string_view text, int width) -> std::expected<std::size_t, Error>
        {
            constexpr std::size_t initial = 128;
            auto bytes = std::min(initial, std::size(text));

            for (;;)
            {
                constexpr unsigned char mask = 0xC0;
                constexpr unsigned char continuation = 0x80;

                while (bytes < std::size(text) && (static_cast<unsigned char>(text[bytes]) & mask) == continuation)
                {
                    ++bytes;
                }

                std::size_t fit{};

                if (!TTF_MeasureString(font, std::data(text), bytes, width, nullptr, &fit))
                {
                    return SDLError(ErrorCode::TextRenderingFailed, "TTF_MeasureString");
                }

                if (fit < bytes || bytes == std::size(text))
                {
                    return fit;
                }

                bytes += std::min(bytes, std::size(text) - bytes);
            }
        }
    }

    [[nodiscard]] extern auto WrapLine(TTF_Font* font, std::string_view text, TextLayoutOptions options) -> std::expected<std::string_view, Error>
    {
        if (options.width == 0 || options.wrap == TextWrap::None || std::empty(text))
        {
            return text;
        }

        const auto fit = font != nullptr ? FontFit(font, text, options.width) : BitmapFit(text, options.width);

        if (!fit)
        {
            return std::unexpected{fit.error()};
        }

        if (*fit >= std::size(text))
        {
            return text;
        }

        if (*fit == 0)
        {
            // Even a single glyph wider than the box must make progress.
            const auto* next = std::data(text);
            auto remaining = std::size(text);
            std::ignore = SDL_StepUTF8(&next, &remaining);
            return text.substr(0, std::size(text) - remaining);
        }

        const auto prefix = text.substr(0, *fit);
        const auto space = prefix.find_last_of(" \t");

        // An indented word that cannot fit should still use the rest of its row.
        if (options.wrap == TextWrap::Word && space != std::string_view::npos && prefix.find_first_not_of(" \t") < space)
        {
            return prefix.substr(0, space + 1);
        }

        return prefix;
    }

    [[nodiscard]] extern auto ValidLayoutOptions(TextLayoutOptions options) -> bool
    {
        const auto [width, wrap, alignment] = options;
        return width >= 0 && (wrap == TextWrap::None || wrap == TextWrap::Word || wrap == TextWrap::Character)
               && (alignment == TextAlignment::Left || alignment == TextAlignment::Center || alignment == TextAlignment::Right);
    }

    // Measurement and drawing use the same line boundaries, including the last empty row.
    [[nodiscard]] extern auto LayoutLines(std::string_view text, TTF_Font* font, TextLayoutOptions options, const auto& visit)
        -> std::expected<Size, Error>
    {
        if (!ValidLayoutOptions(options))
        {
            return std::unexpected{Error{.code = ErrorCode::TextRenderingFailed, .message = "Invalid text layout options"}};
        }

        if (text.contains('\0'))
        {
            return std::unexpected{Error{.code = ErrorCode::TextRenderingFailed, .message = "Text contains an embedded null character"}};
        }

        constexpr int limit = std::numeric_limits<int>::max();
        const int advance = LineAdvance(font);
        const bool empty = std::empty(text);
        Size bounds{.width = options.width};
        int top{};
        auto paragraph = text.substr(0, text.find_first_of("\r\n"));

        for (;;)
        {
            const auto line = WrapLine(font, paragraph, options);

            if (!line)
            {
                return std::unexpected{line.error()};
            }

            const auto size = visit(*line, top);

            if (!size)
            {
                return std::unexpected{size.error()};
            }

            if (size->width < 0 || size->height < 0 || size->height > limit - top)
            {
                return TextTooLarge();
            }

            bounds.width = std::max(bounds.width, size->width);
            bounds.height = std::max(bounds.height, top + size->height);
            text.remove_prefix(std::size(*line));
            paragraph.remove_prefix(std::size(*line));

            if (std::empty(text))
            {
                return empty ? Size{} : bounds;
            }

            if (std::empty(paragraph))
            {
                text.remove_prefix(text.starts_with("\r\n") ? 2 : 1);
                paragraph = text.substr(0, text.find_first_of("\r\n"));
            }

            if (advance <= 0 || advance > limit - top)
            {
                return TextTooLarge();
            }

            top += advance;
        }
    }
}
