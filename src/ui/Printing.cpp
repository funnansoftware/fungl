module fungl.ui;

import std;
import fungl;
import :registry;

extern "C++" namespace fungl::ui
{
    namespace
    {
        constexpr Color White{.r = 1, .g = 1, .b = 1};
        constexpr Color Transparent{.a = 0};

        [[nodiscard]] auto Contrast(Color ink) -> Color
        {
            constexpr float threshold = 0.5F;
            constexpr Color weights{.r = 0.299F, .g = 0.587F, .b = 0.114F};
            const float brightness = (weights.r * ink.r) + (weights.g * ink.g) + (weights.b * ink.b);
            return brightness < threshold ? White : Color{};
        }

        [[nodiscard]] auto Opaque(Color color) -> Color
        {
            color.a = 1;
            return color;
        }

        [[nodiscard]] auto Mix(Color base, Color tint, float amount) -> Color
        {
            return {.r = std::lerp(base.r, tint.r, amount),
                    .g = std::lerp(base.g, tint.g, amount),
                    .b = std::lerp(base.b, tint.b, amount),
                    .a = std::lerp(base.a, tint.a, amount)};
        }

        [[nodiscard]] auto Over(Color base, Color tint) -> Color
        {
            const auto alpha = tint.a + (base.a * (1 - tint.a));

            if (alpha == 0)
            {
                return base;
            }

            auto result = Mix(base, tint, tint.a / alpha);
            result.a = alpha;
            return result;
        }

        auto DrawFocus(DrawList& list, const PaintContext& context) -> void
        {
            constexpr int margin = 3;
            constexpr int limit = std::numeric_limits<int>::max() - (2 * margin);
            const auto color = context.palette.focus;

            if (color.a == 0 || context.size.width > limit || context.size.height > limit)
            {
                return;
            }

            const auto band = [&](int offset, float width, Color ink)
            {
                const auto outer = static_cast<float>(offset);
                list.draw(Rectangle{.position = {.x = -outer, .y = -outer},
                                    .size = {.width = context.size.width + (2 * offset), .height = context.size.height + (2 * offset)},
                                    .color = Transparent,
                                    .outline = {.color = ink, .thickness = width},
                                    .radius = context.style.cornerRadius + outer});
            };
            band(margin, 2, color);
            band(1, 1, Contrast(color));
        }

        // Keep at least half the shorter dimension for ink. The selection mark is
        // independent of the normal outline and remains visible with zero border.
        auto DrawSwatch(DrawList& list, Rectangle area, bool checked, bool feedback) -> void
        {
            constexpr float maximumEdge = 0.25F;
            const auto shorter = std::min(area.size.width, area.size.height);
            const float available = static_cast<float>(shorter) * maximumEdge;
            auto& width = area.outline.thickness;
            width = std::min(available, width == 0 && feedback ? 1.0F : width);
            list.draw(area);

            if (!checked)
            {
                return;
            }

            const int inset = std::min(static_cast<int>(std::ceil(width)) + 1, (shorter - 1) / 2);
            const auto offset = static_cast<float>(inset);
            area.position = {.x = offset, .y = offset};
            area.size.width -= 2 * inset;
            area.size.height -= 2 * inset;
            area.radius = std::max(0.0F, area.radius - offset);
            area.outline = {.color = Contrast(area.color), .thickness = std::min(1.0F, static_cast<float>(shorter - (2 * inset)) * maximumEdge)};
            area.color = Transparent;
            list.draw(area);
        }

        auto DrawButton(DrawList& list, const PaintContext& context) -> void
        {
            const auto& palette = context.palette;
            const bool checked = context.state.test(ControlState::Checked);
            const bool disabled = context.state.test(ControlState::Disabled);
            const bool pressed = !disabled && context.state.test(ControlState::Pressed);
            const bool hovered = !disabled && context.state.test(ControlState::Hovered);
            auto fill = checked ? palette.accent : palette.background;
            auto border = checked ? palette.accent : palette.border;

            if (disabled)
            {
                constexpr float fillFade = 0.8F;
                constexpr float edgeFade = 0.55F;
                fill = Mix(fill, palette.disabledBackground, fillFade);
                border = Mix(border, Opaque(palette.pressed), edgeFade);
            }
            else if (pressed || hovered)
            {
                const auto tint = pressed ? palette.pressed : palette.hovered;
                fill = Over(fill, tint);
                border = Opaque(tint);
            }

            float width = context.style.borderWidth;

            if (checked || pressed)
            {
                width = Reserved(context.kind, width);
            }
            else if (width > 0 && hovered)
            {
                width += 1;
            }

            const Rectangle area{.size = context.size,
                                 .color = context.swatch.value_or(fill),
                                 .outline = {.color = border, .thickness = width},
                                 .radius = context.style.cornerRadius};

            if (context.swatch)
            {
                DrawSwatch(list, area, checked, disabled || pressed || hovered);
            }
            else
            {
                list.draw(area);
            }

            if (context.state.test(ControlState::Focused))
            {
                DrawFocus(list, context);
            }
        }

        // Probe dimensions only. Preparing masks for the original string or each
        // candidate prefix would make shortening a long caption prohibitively expensive.
        [[nodiscard]] auto Fit(Text& label, std::string_view source, Point space, float ratio) -> std::expected<Size, Error>
        {
            // The space is rebuilt from window edges, so a box sized for its caption
            // can come out a rounding step short. Allow an invisible overhang.
            constexpr float slack = 1.0F / 64;
            space = space + Point{.x = slack, .y = slack};
            auto full = label.measure(source);

            if (!full)
            {
                label.text = source;
                return full;
            }

            const auto width = [&](Size size) { return static_cast<float>(size.width) * ratio; };
            const auto height = [&](Size size) { return static_cast<float>(size.height) * ratio; };

            if (height(*full) > space.y)
            {
                return Size{};
            }

            if (width(*full) <= space.x)
            {
                label.text = source;
                return full;
            }

            constexpr std::string_view dots = "...";
            label.text = dots;
            auto best = label.measure(dots);

            if (!best)
            {
                return best;
            }

            if (width(*best) > space.x || height(*best) > space.y)
            {
                return Size{};
            }

            auto first = 0UZ;
            auto last = std::size(source);

            while (last - first > 1)
            {
                auto end = std::midpoint(first, last);
                constexpr unsigned char mask = 0xC0;
                constexpr unsigned char continuation = 0x80;

                while (end > first && (static_cast<unsigned char>(source[end]) & mask) == continuation)
                {
                    --end;
                }

                if (end == first)
                {
                    ++end;

                    while (end < last && (static_cast<unsigned char>(source[end]) & mask) == continuation)
                    {
                        ++end;
                    }
                }

                if (end == last)
                {
                    break;
                }

                label.text.assign(source.substr(0, end)).append(dots);
                auto candidate = label.measure(label.text);

                if (!candidate)
                {
                    return candidate;
                }

                if (width(*candidate) <= space.x && height(*candidate) <= space.y)
                {
                    first = end;
                    best = candidate;
                }
                else
                {
                    last = end;
                }
            }

            label.text.assign(source.substr(0, first)).append(dots);
            return best;
        }

        auto DrawText(DrawList& list, const PaintContext& context, Bounds area, Align align) -> void
        {
            if (std::empty(context.text) || area.empty())
            {
                return;
            }

            Caption bitmap;
            auto& caption = (context.caption != nullptr) ? *context.caption : bitmap;
            auto& label = caption.text;
            const float ratio = context.style.fontSize / caption.baseSize;
            label.color = context.captionColor();
            label.rasterScale = context.rasterScale * ratio;
            const Point space{.x = area.right - area.left, .y = area.bottom - area.top};
            const auto size = Fit(label, context.text, space, ratio);

            if (!size)
            {
                // DrawList records the same text error on the failed capture.
                list.draw(label);
                return;
            }

            if (size->width == 0 || size->height == 0)
            {
                return;
            }

            const float left = area.left + Offset(align, space.x - (static_cast<float>(size->width) * ratio));
            const float top = area.top + ((space.y - (static_cast<float>(size->height) * ratio)) * 0.5F);
            // Undo canvas rounding for text metrics, so fractional preferred boxes still fit.
            const auto fit = caption.fit;
            list.draw(label, {.xx = ratio / fit.x, .yy = ratio / fit.y, .tx = left / fit.x, .ty = top / fit.y});
        }
    }

    auto PaintContext::captionColor() const -> Color
    {
        if (state.test(ControlState::Disabled))
        {
            return palette.disabled;
        }

        if (swatch)
        {
            return Contrast(*swatch);
        }

        return state.test(ControlState::Checked) ? palette.accentForeground : palette.foreground;
    }

    auto PaintContext::drawCaption(DrawList & list, Bounds box, Align align) const -> void
    {
        const auto fit = (caption != nullptr) ? caption->fit : Point{.x = 1, .y = 1};
        DrawText(list, *this, {.left = box.left * fit.x, .top = box.top * fit.y, .right = box.right * fit.x, .bottom = box.bottom * fit.y}, align);
    }

    auto PaintContext::drawDefault(DrawList & list) const -> void
    {
        if (kind == PaintKind::Panel)
        {
            list.draw(Rectangle{.size = size,
                                .color = palette.surface,
                                .outline = {.color = palette.border, .thickness = style.borderWidth},
                                .radius = style.cornerRadius});
            return;
        }

        if (kind != PaintKind::Label)
        {
            DrawButton(list, *this);
        }

        const auto fit = (caption != nullptr) ? caption->fit : Point{.x = 1, .y = 1};
        const auto edge = Reserved(kind, style.borderWidth);
        const Bounds area{.left = edge + style.padding.left,
                          .top = edge + style.padding.top,
                          .right = (static_cast<float>(size.width) * fit.x) - edge - style.padding.right,
                          .bottom = (static_cast<float>(size.height) * fit.y) - edge - style.padding.bottom};
        DrawText(list, *this, area, style.captionAlign);
    }
}
