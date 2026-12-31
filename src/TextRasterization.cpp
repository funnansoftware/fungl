module;

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

module fungl;

import std;
import :bitmap_font;
import :sdl_deleter;
import :sdl_error;
import :prepared_text;
import :text_lines;
import :texture_upload;

namespace fungl::detail
{
    auto PreparedText::loadBitmap() -> void
    {
        for (const auto& line : lines)
        {
            const auto* next = std::data(line.content);
            auto remaining = std::size(line.content);
            int offset{};

            while (remaining != 0)
            {
                const auto code = SDL_StepUTF8(&next, &remaining);

                if (code != ' ')
                {
                    const char character = code <= '~' ? static_cast<char>(code) : '?';
                    glyphs.push_back({.x = line.left + offset, .y = line.top, .character = character});
                }

                offset += BitmapFont::Advance;
            }
        }
    }

    auto PreparedText::measureMasks(TTF_Font* font) -> std::expected<void, Error>
    {
        for (auto& line : lines)
        {
            if (line.mask || line.size.width == 0)
            {
                continue;
            }

            // Hinting and rounding can change advances at the raster size.
            // Measure the same text slice without rewrapping it.
            auto pixels = line.size;

            if (rasterScale != 1)
            {
                auto measured = MeasureLine(font, line.content);

                if (!measured)
                {
                    return std::unexpected{std::move(measured.error())};
                }

                pixels = *measured;
            }

            if (auto valid = ValidateTextureSize(pixels, ErrorCode::TextRenderingFailed); !valid)
            {
                return valid;
            }

            line.rect = {.width = pixels.width, .height = pixels.height};
        }

        return {};
    }

    // Pack adjacent changes into one upload. Each line keeps a separate source rectangle so
    // editing a single line later never requires rasterizing the rest of the group again.
    auto PreparedText::rasterize(TTF_Font* font) -> std::expected<void, Error>
    {
        if (font == nullptr)
        {
            loadBitmap();
            return {};
        }

        if (auto measured = measureMasks(font); !measured)
        {
            return measured;
        }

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
                auto& next = pending[count];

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

    auto PreparedText::renderLine(TTF_Font* font, Line& line, TextMask& mask) -> std::expected<void, Error>
    {
        constexpr SDL_Color white{.r = 255, .g = 255, .b = 255, .a = 255};
        const std::unique_ptr<SDL_Surface, SDLDeleter<SDL_DestroySurface>> surface{
            TTF_RenderText_Blended(font, std::data(line.content), std::size(line.content), white)};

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
}
