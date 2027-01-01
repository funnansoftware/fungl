module;

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

module fungl;

import std;
import :face;
import :file;
import :prepared_text;
import :sdl_error;
import :text_lines;

namespace fungl
{
    namespace
    {
        [[nodiscard]] auto ValidFontSize(float size) noexcept -> bool
        {
            // SDL_ttf stores the point size in fixed-point units.
            constexpr int unitsPerPoint = 64;
            return size > 0 && std::isfinite(size) && double{size} * unitsPerPoint <= std::numeric_limits<int>::max();
        }
    }

    Font::Font(std::shared_ptr<Face> face) noexcept : face_{std::move(face)}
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

        auto face = std::make_shared<Face>();
        face->stream = std::move(*file);
        return fromStream(std::move(face), size);
    }

    auto Font::create(std::span<const std::byte> data, float size) -> std::expected<Font, Error>
    {
        if (std::empty(data))
        {
            return std::unexpected{Error{.code = ErrorCode::FontLoadFailed, .message = "Font data is empty"}};
        }

        auto face = std::make_shared<Face>();
        face->bytes.assign(std::begin(data), std::end(data));
        face->stream.reset(SDL_IOFromConstMem(std::data(face->bytes), std::size(face->bytes)));

        if (!face->stream)
        {
            return detail::SDLError(ErrorCode::FontLoadFailed, "SDL_IOFromConstMem");
        }

        return fromStream(std::move(face), size);
    }

    auto Font::fromStream(std::shared_ptr<Face> face, float size) -> std::expected<Font, Error>
    {
        if (!ValidFontSize(size))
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

    auto Font::Face::rasterFont(float scale) -> std::expected<TTF_Font*, Error>
    {
        if (scale == 1 || !TTF_FontIsScalable(handle.get()))
        {
            return handle.get();
        }

        const float size = TTF_GetFontSize(handle.get()) * scale;

        if (!ValidFontSize(size))
        {
            return detail::TextTooLarge();
        }

        // Changing size flushes the face's glyph cache. Keep the two most recent
        // raster sizes separate from each other and from the layout face.
        auto& [recent, previous] = scaled;

        if (recent && TTF_GetFontSize(recent.get()) == size)
        {
            return recent.get();
        }

        if (!previous)
        {
            previous.reset(TTF_CopyFont(handle.get()));

            if (!previous)
            {
                return detail::SDLError(ErrorCode::TextRenderingFailed, "TTF_CopyFont");
            }
        }

        if (TTF_GetFontSize(previous.get()) != size && !TTF_SetFontSize(previous.get(), size))
        {
            return detail::SDLError(ErrorCode::TextRenderingFailed, "TTF_SetFontSize");
        }

        std::swap(recent, previous);
        return recent.get();
    }

    auto Font::Face::caption(std::string_view text, float density) const -> std::shared_ptr<const detail::PreparedText>
    {
        for (const auto& cached : captions)
        {
            if (!cached || (cached->rasterScale == density && cached->source == text))
            {
                return cached;
            }
        }

        return {};
    }

    auto Font::Face::remember(const std::shared_ptr<detail::PreparedText>& prepared) -> void
    {
        if (std::size(prepared->lines) != 1)
        {
            return;
        }

        // Bound both mask storage and the extra row padding of GPU uploads.
        constexpr auto maxPixels = 16UZ * 1024;
        constexpr int maxHeight = 128;
        auto& line = prepared->lines.front();
        auto& mask = line.mask;

        if (!mask || mask->size.height > maxHeight || std::size(mask->pixels) > maxPixels || line.rect.height != mask->size.height)
        {
            return;
        }

        // Nearby sizes can rasterize identically. Matching dimensions alone are
        // insufficient: hinting can move strokes without changing the extent.
        for (const auto& cached : captions)
        {
            if (!cached)
            {
                break;
            }

            const auto& prior = cached->lines.front().mask;

            if (cached->source == prepared->source && prior->size == mask->size && prior->pixels == mask->pixels)
            {
                mask = prior;
                break;
            }
        }

        captions[nextCaption] = prepared;
        nextCaption = (nextCaption + 1) % CaptionCount;
    }

    auto Font::size() const noexcept -> float
    {
        return face_ ? TTF_GetFontSize(face_->handle.get()) : 0;
    }

    auto Font::measure(std::string_view utf8, TextLayoutOptions options) const -> std::expected<Size, Error>
    {
        if (!face_)
        {
            return std::unexpected{Error{.code = ErrorCode::TextRenderingFailed, .message = "Font has been moved from"}};
        }

        auto* const font = face_->handle.get();
        return detail::LayoutLines(utf8, font, options, [font](std::string_view line, int) { return detail::MeasureLine(font, line); });
    }

    auto Font::measureBytes(std::span<const std::byte> utf8, TextLayoutOptions options) const -> std::expected<Size, Error>
    {
        return measure(detail::CopyUtf8(utf8), options);
    }

    auto Font::layout(std::string_view utf8, TextLayoutOptions options) const -> std::expected<TextLayout, Error>
    {
        if (!face_)
        {
            return std::unexpected{Error{.code = ErrorCode::TextRenderingFailed, .message = "Font has been moved from"}};
        }

        auto* const font = face_->handle.get();
        detail::PreparedText prepared{utf8, options};

        if (auto result = prepared.measure(font); !result)
        {
            return std::unexpected{std::move(result.error())};
        }

        return prepared.snapshot(font, {}, 1);
    }

    auto Font::layoutBytes(std::span<const std::byte> utf8, TextLayoutOptions options) const -> std::expected<TextLayout, Error>
    {
        return layout(detail::CopyUtf8(utf8), options);
    }
}
