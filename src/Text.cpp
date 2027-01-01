module;

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

module fungl;

import std;
import :bitmap_font;
import :face;
import :prepared_text;
import :text_lines;

namespace fungl
{
    namespace
    {
        [[nodiscard]] auto ShareCaption(const Text& label, float density, const detail::PreparedText* previous) -> bool
        {
            constexpr auto maxBytes = 256UZ;

            // Keep the line-packing and incremental-edit paths for wrapped or
            // multiline text. The built-in bitmap atlas already shares its masks.
            return density != 1 && std::size(label.text) <= maxBytes && label.layoutOptions == TextLayoutOptions{}
                   && label.text.find_first_of("\r\n") == std::string::npos
                   && (previous == nullptr || (previous->options == TextLayoutOptions{} && std::size(previous->lines) <= 1));
        }

        [[nodiscard]] auto PrepareLayout(const Text& label, float density, auto* face, const detail::PreparedText* previous)
            -> std::expected<std::shared_ptr<const detail::PreparedText>, Error>
        {
            const bool share = face != nullptr && ShareCaption(label, density, previous);

            if (share)
            {
                if (auto cached = face->caption(label.text, density))
                {
                    return cached;
                }
            }

            auto next = std::make_shared<detail::PreparedText>(label.text, label.layoutOptions, density);
            auto* const font = face != nullptr ? face->handle.get() : nullptr;

            if (auto measured = next->measure(font, previous); !measured)
            {
                return std::unexpected{std::move(measured.error())};
            }

            auto raster = face != nullptr ? face->rasterFont(density) : std::expected<TTF_Font*, Error>{nullptr};

            if (!raster)
            {
                return std::unexpected{std::move(raster.error())};
            }

            if (auto ready = next->rasterize(*raster); !ready)
            {
                return std::unexpected{std::move(ready.error())};
            }

            if (share)
            {
                face->remember(next);
            }

            return next;
        }
    }

    auto Text::create(const Font& font, std::string_view utf8) -> std::expected<Text, Error>
    {
        return fromBytes(font, std::as_bytes(std::span{utf8}));
    }

    auto Text::fromBytes(const Font& font, std::span<const std::byte> utf8) -> std::expected<Text, Error>
    {
        Text result{font};
        result.text = detail::CopyUtf8(utf8);

        if (auto ready = result.prepare(); !ready)
        {
            return std::unexpected{std::move(ready.error())};
        }

        return result;
    }

    auto Text::measure(std::string_view utf8) const -> std::expected<Size, Error>
    {
        if (face_)
        {
            return Font{*face_}.measure(utf8, layoutOptions);
        }

        return detail::LayoutLines(utf8, nullptr, layoutOptions, [](std::string_view line, int) { return detail::MeasureBitmap(line); });
    }

    auto Text::prepare() const -> std::expected<void, Error>
    {
        if (scale <= 0)
        {
            return std::unexpected{Error{.code = ErrorCode::TextRenderingFailed, .message = "Text scale must be positive"}};
        }

        if (face_ && !*face_)
        {
            return std::unexpected{Error{.code = ErrorCode::TextRenderingFailed, .message = "Font has been moved from"}};
        }

        const float density = face_ ? rasterScale : 1.0F;

        if (density <= 0 || !std::isfinite(density))
        {
            return std::unexpected{Error{.code = ErrorCode::TextRenderingFailed, .message = "Text raster scale must be finite and positive"}};
        }

        // Compare the contents even when the string's address and length are unchanged.
        if (!layout_ || layout_->source != text || layout_->options != layoutOptions || layout_->rasterScale != density)
        {
            auto next = PrepareLayout(*this, density, face_ ? face_->get() : nullptr, layout_.get());

            if (!next)
            {
                return std::unexpected{std::move(next.error())};
            }

            layout_ = *std::move(next);
        }

        const auto limit = std::numeric_limits<int>::max() / scale;

        if (layout_->size.width > limit || layout_->size.height > limit)
        {
            return detail::TextTooLarge();
        }

        return {};
    }

    auto Text::size() const -> std::expected<Size, Error>
    {
        if (auto ready = prepare(); !ready)
        {
            return std::unexpected{std::move(ready.error())};
        }

        return Size{.width = layout_->size.width * scale, .height = layout_->size.height * scale};
    }

    auto Text::layout() const -> std::expected<TextLayout, Error>
    {
        if (auto ready = prepare(); !ready)
        {
            return std::unexpected{std::move(ready.error())};
        }

        return layout_->snapshot(face_ ? (*face_)->handle.get() : nullptr, position, scale);
    }

    auto Text::draw(DrawList& list) const -> void
    {
        if (auto ready = prepare(); !ready)
        {
            list.recordError(std::move(ready.error()));
            return;
        }

        if (std::empty(text))
        {
            return;
        }

        const auto quad = [&](int x, int y, Size size, TextureRect rect, const auto& mask)
        {
            const Point origin{.x = position.x + static_cast<float>(x * scale), .y = position.y + static_cast<float>(y * scale)};
            const Size extent{.width = size.width * scale, .height = size.height * scale};
            list.drawQuad(DrawList::makeQuad(origin, extent, color, rect), mask);
        };

        if (!face_)
        {
            const auto& atlas = detail::BitmapFont::atlas();
            constexpr Size cell{.width = detail::BitmapFont::Width, .height = detail::BitmapFont::Height};

            for (const auto& glyph : layout_->glyphs)
            {
                quad(glyph.x, glyph.y, cell, detail::BitmapFont::glyph(glyph.character), atlas);
            }

            return;
        }

        for (const auto& line : layout_->lines)
        {
            if (line.visible)
            {
                quad(line.left, line.top, line.size, line.rect, line.mask);
            }
        }
    }
}
