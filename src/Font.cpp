module;

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

module fungl;

import std;
import :face;
import :file;
import :sdl_error;

namespace fungl
{
    Font::Font(std::unique_ptr<Face> face) noexcept : face_{std::move(face)}
    {
    }

    Font::~Font() = default;
    Font::Font(Font&&) noexcept = default;
    auto Font::operator=(Font&&) noexcept -> Font& = default;

    auto Font::create(const std::filesystem::path& path, float size) -> std::expected<Font, Error>
    {
        auto file = detail::OpenFile(path, ErrorCode::FontLoadFailed);

        if (!file)
        {
            return std::unexpected{std::move(file.error())};
        }

        auto face = std::make_unique<Face>();
        face->stream = std::move(*file);
        return fromStream(std::move(face), size);
    }

    auto Font::create(std::span<const std::byte> data, float size) -> std::expected<Font, Error>
    {
        if (std::empty(data))
        {
            return std::unexpected{Error{.code = ErrorCode::FontLoadFailed, .message = "Font data is empty"}};
        }

        auto face = std::make_unique<Face>();
        face->bytes.assign(std::begin(data), std::end(data));
        face->stream.reset(SDL_IOFromConstMem(std::data(face->bytes), std::size(face->bytes)));

        if (!face->stream)
        {
            return detail::SDLError(ErrorCode::FontLoadFailed, "SDL_IOFromConstMem");
        }

        return fromStream(std::move(face), size);
    }

    auto Font::fromStream(std::unique_ptr<Face> face, float size) -> std::expected<Font, Error>
    {
        // SDL_ttf stores the point size in fixed-point units.
        constexpr int unitsPerPoint = 64;

        if (size <= 0 || !std::isfinite(size) || double{size} * unitsPerPoint > std::numeric_limits<int>::max())
        {
            return std::unexpected{Error{.code = ErrorCode::FontLoadFailed, .message = "Invalid font size"}};
        }

        face->initialized = TTF_Init();

        if (!face->initialized)
        {
            return detail::SDLError(ErrorCode::FontLoadFailed, "TTF_Init");
        }

        face->handle.reset(TTF_OpenFontIO(face->stream.get(), false, size));

        if (!face->handle)
        {
            return detail::SDLError(ErrorCode::FontLoadFailed, "TTF_OpenFontIO");
        }

        return Font{std::move(face)};
    }

    auto Font::prepare(std::string_view utf8) const -> std::expected<std::string, Error>
    {
        if (!face_)
        {
            return std::unexpected{Error{.code = ErrorCode::TextRenderingFailed, .message = "Font has been moved from"}};
        }

        if (utf8.contains('\0'))
        {
            return std::unexpected{Error{.code = ErrorCode::TextRenderingFailed, .message = "Text contains an embedded null character"}};
        }

        // SDL_ttf recognizes LF and CRLF. Normalize standalone carriage returns.
        std::string text{utf8};

        for (auto current = std::begin(text); current != std::end(text); ++current)
        {
            if (*current == '\r' && (std::next(current) == std::end(text) || *std::next(current) != '\n'))
            {
                *current = '\n';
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

        if (!std::empty(*text) && !TTF_GetStringSizeWrapped(face_->handle.get(), text->c_str(), std::size(*text), 0, &size.width, &size.height))
        {
            return detail::SDLError(ErrorCode::TextRenderingFailed, "TTF_GetStringSizeWrapped");
        }

        return size;
    }
}
