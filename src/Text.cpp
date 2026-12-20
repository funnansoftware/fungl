module;

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

module fungl;

import std;
import :face;
import :sdl_error;
import :text_mask;

namespace fungl
{
    auto Text::create(const Font& font, std::string_view utf8) -> std::expected<Text, Error>
    {
        return fromBytes(font, std::as_bytes(std::span{utf8}));
    }

    auto Text::fromBytes(const Font& font, std::span<const std::byte> utf8) -> std::expected<Text, Error>
    {
        auto text = font.prepare(utf8);

        if (!text)
        {
            return std::unexpected{std::move(text.error())};
        }

        if (std::empty(*text))
        {
            return Text{nullptr};
        }

        constexpr SDL_Color white{.r = 255, .g = 255, .b = 255, .a = 255};
        const std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface{
            TTF_RenderText_Blended_Wrapped(font.face_->handle.get(), text->c_str(), std::size(*text), white, 0), SDL_DestroySurface};

        if (!surface)
        {
            return detail::SDLError(ErrorCode::TextRenderingFailed, "TTF_RenderText_Blended_Wrapped");
        }

        // The blended surface contains ARGB8888 pixels with possibly padded rows.
        auto mask = std::make_shared<detail::TextMask>();
        mask->size = {.width = surface->w, .height = surface->h};
        const auto width = static_cast<std::size_t>(surface->w);
        const auto height = static_cast<std::size_t>(surface->h);
        const auto pitch = static_cast<std::size_t>(surface->pitch) / sizeof(Uint32);
        const std::span pixels{static_cast<const Uint32*>(surface->pixels), pitch * height};
        mask->pixels.resize(width * height);
        auto output = std::begin(mask->pixels);

        constexpr auto extractAlpha = [](Uint32 pixel)
        {
            constexpr int alphaShift = 24;
            return static_cast<std::uint8_t>(pixel >> alphaShift);
        };

        for (std::size_t y = 0; y < height; ++y)
        {
            const auto row = pixels.subspan(y * pitch, width);
            output = std::ranges::transform(row, output, extractAlpha).out;
        }

        if (std::ranges::all_of(mask->pixels, [](auto alpha) { return alpha == 0; }))
        {
            mask->pixels.clear();
        }

        return Text{std::move(mask)};
    }
}
