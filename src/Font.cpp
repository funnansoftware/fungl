module;

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

module fungl;

import std;
import :sdl_error;
import :text_mask;

namespace fungl
{
    struct Font::Face
    {
        // FreeType can read from the stream until the face is closed.
        std::vector<std::byte> bytes;
        std::unique_ptr<SDL_IOStream, decltype(&SDL_CloseIO)> stream{nullptr, SDL_CloseIO};
        TTF_Font* handle{};
        bool initialized{};

        ~Face()
        {
            if (initialized)
            {
                TTF_CloseFont(handle);
                TTF_Quit();
            }
        }
    };

    Font::Font(std::unique_ptr<Face> face) noexcept : face_{std::move(face)}
    {
    }

    Font::~Font() = default;
    Font::Font(Font&&) noexcept = default;
    auto Font::operator=(Font&&) noexcept -> Font& = default;

    auto Font::create(const std::filesystem::path& path, float size) -> std::expected<Font, Error>
    {
        std::u8string utf8;

        try
        {
            utf8 = path.u8string();
        }
        catch (const std::system_error& error)
        {
            return std::unexpected{Error{ErrorCode::FontLoadFailed, error.what()}};
        }

        if (std::empty(utf8) || utf8.contains(u8'\0'))
        {
            return std::unexpected{Error{ErrorCode::FontLoadFailed, "Invalid font path"}};
        }

        auto face = std::make_unique<Face>();
        face->stream.reset(SDL_IOFromFile(std::data(bytes(utf8)), "rb"));

        if (!face->stream)
        {
            return detail::sdlError(ErrorCode::FontLoadFailed, "SDL_IOFromFile");
        }

        return fromStream(std::move(face), size);
    }

    auto Font::create(std::span<const std::byte> data, float size) -> std::expected<Font, Error>
    {
        if (std::empty(data))
        {
            return std::unexpected{Error{ErrorCode::FontLoadFailed, "Font data is empty"}};
        }

        auto face = std::make_unique<Face>();
        face->bytes.assign(std::begin(data), std::end(data));
        face->stream.reset(SDL_IOFromConstMem(std::data(face->bytes), std::size(face->bytes)));

        if (!face->stream)
        {
            return detail::sdlError(ErrorCode::FontLoadFailed, "SDL_IOFromConstMem");
        }

        return fromStream(std::move(face), size);
    }

    auto Font::fromStream(std::unique_ptr<Face> face, float size) -> std::expected<Font, Error>
    {
        // SDL_ttf converts the size to integer units of 1/64 point.
        if (size <= 0 || !std::isfinite(size) || double{size} * 64 > std::numeric_limits<int>::max())
        {
            return std::unexpected{Error{ErrorCode::FontLoadFailed, "Invalid font size"}};
        }

        face->initialized = TTF_Init();

        if (!face->initialized)
        {
            return detail::sdlError(ErrorCode::FontLoadFailed, "TTF_Init");
        }

        face->handle = TTF_OpenFontIO(face->stream.get(), false, size);

        if (!face->handle)
        {
            return detail::sdlError(ErrorCode::FontLoadFailed, "TTF_OpenFontIO");
        }

        return Font{std::move(face)};
    }

    auto Font::prepare(std::string_view utf8) const -> std::expected<std::string, Error>
    {
        if (!face_)
        {
            return std::unexpected{Error{ErrorCode::TextRenderingFailed, "Font has been moved from"}};
        }

        if (utf8.contains('\0'))
        {
            return std::unexpected{Error{ErrorCode::TextRenderingFailed, "Text contains an embedded null character"}};
        }

        // SDL_ttf recognizes LF and CRLF. Normalize standalone carriage returns.
        std::string text{utf8};

        for (std::size_t i = 0; i < std::size(text); ++i)
        {
            if (text[i] == '\r' && (i + 1 == std::size(text) || text[i + 1] != '\n'))
            {
                text[i] = '\n';
            }
        }

        // SDL_ttf consumes a final newline. Preserve the last empty line.
        if (text.ends_with('\n'))
        {
            text.push_back('\n');
        }

        return text;
    }

    auto Font::measure(std::string_view utf8) const -> std::expected<Size, Error>
    {
        auto text = prepare(utf8);

        if (!text)
        {
            return std::unexpected{std::move(text.error())};
        }

        Size size{};

        if (!std::empty(*text) && !TTF_GetStringSizeWrapped(face_->handle, text->c_str(), std::size(*text), 0, &size.width, &size.height))
        {
            return detail::sdlError(ErrorCode::TextRenderingFailed, "TTF_GetStringSizeWrapped");
        }

        return size;
    }

    auto Text::create(const Font& font, std::string_view utf8) -> std::expected<Text, Error>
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

        constexpr SDL_Color white{255, 255, 255, 255};
        const std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface{
            TTF_RenderText_Blended_Wrapped(font.face_->handle, text->c_str(), std::size(*text), white, 0), SDL_DestroySurface};

        if (!surface)
        {
            return detail::sdlError(ErrorCode::TextRenderingFailed, "TTF_RenderText_Blended_Wrapped");
        }

        // The blended surface contains ARGB8888 pixels with possibly padded rows.
        auto mask = std::make_shared<detail::TextMask>();
        mask->size = {surface->w, surface->h};
        const auto width = static_cast<std::size_t>(surface->w);
        const auto height = static_cast<std::size_t>(surface->h);
        const auto pitch = static_cast<std::size_t>(surface->pitch) / sizeof(Uint32);
        mask->pixels.resize(width * height);

        for (std::size_t y = 0; y < height; ++y)
        {
            const auto* row = static_cast<const Uint32*>(surface->pixels) + y * pitch;

            for (std::size_t x = 0; x < width; ++x)
            {
                mask->pixels[y * width + x] = static_cast<std::uint8_t>(row[x] >> 24);
            }
        }

        if (std::ranges::all_of(mask->pixels, [](auto alpha) { return alpha == 0; }))
        {
            mask->pixels.clear();
        }

        return Text{std::move(mask)};
    }
}
