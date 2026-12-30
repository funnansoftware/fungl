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

        // Compare the contents even when the string's address and length are unchanged.
        if (!layout_ || layout_->source != text || layout_->options != layoutOptions)
        {
            auto next = std::make_shared<detail::PreparedText>(text, layoutOptions);
            auto* const font = face_ ? (*face_)->handle.get() : nullptr;

            if (auto measured = next->measure(font, layout_.get()); !measured)
            {
                return measured;
            }

            if (auto ready = next->rasterize(font); !ready)
            {
                return ready;
            }

            layout_ = std::move(next);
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

        const auto quad = [&](int x, int y, TextureRect rect, const auto& mask)
        {
            const Point origin{.x = position.x + static_cast<float>(x * scale), .y = position.y + static_cast<float>(y * scale)};
            const Size extent{.width = rect.width * scale, .height = rect.height * scale};
            list.drawQuad(DrawList::makeQuad(origin, extent, color, rect), mask);
        };

        if (!face_)
        {
            const auto& atlas = detail::BitmapFont::atlas();

            for (const auto& glyph : layout_->glyphs)
            {
                quad(glyph.x, glyph.y, detail::BitmapFont::glyph(glyph.character), atlas);
            }

            return;
        }

        for (const auto& line : layout_->lines)
        {
            if (line.visible)
            {
                quad(line.left, line.top, line.rect, line.mask);
            }
        }
    }
}
