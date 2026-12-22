module;

#include <SDL3_ttf/SDL_ttf.h>

module fungl:text_lines;

import std;
import :error;
import :sdl_error;
import :size;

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

    // Measurement and rendering use the same line boundaries. Preserve trailing spaces and final empty lines.
    [[nodiscard]] extern auto LayoutLines(std::string_view text, int advance, const auto& visit) -> std::expected<Size, Error>
    {
        if (std::empty(text))
        {
            return Size{};
        }

        if (text.contains('\0'))
        {
            return std::unexpected{Error{.code = ErrorCode::TextRenderingFailed, .message = "Text contains an embedded null character"}};
        }

        Size bounds{};
        int top{};

        for (;;)
        {
            const auto end = text.find_first_of("\r\n");
            const auto size = visit(text.substr(0, end), top);

            if (!size)
            {
                return std::unexpected{size.error()};
            }

            constexpr int limit = std::numeric_limits<int>::max();

            if (size->width < 0 || size->height < 0 || size->height > limit - top)
            {
                return TextTooLarge();
            }

            bounds.width = std::max(bounds.width, size->width);
            bounds.height = std::max(bounds.height, top + size->height);

            if (end == std::string_view::npos)
            {
                return bounds;
            }

            if (advance < 0 || advance > limit - top)
            {
                return TextTooLarge();
            }

            top += advance;
            text.remove_prefix(end);
            text.remove_prefix(text.starts_with("\r\n") ? 2 : 1);
        }
    }
}
