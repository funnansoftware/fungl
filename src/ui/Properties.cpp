module fungl.ui;

import std;
import fungl;
import fungl.scene;
import :registry;

extern "C++" namespace fungl::ui
{
    auto ValidColor(std::optional<Color> color) -> bool
    {
        return !color || (std::isfinite(color->r) && std::isfinite(color->g) && std::isfinite(color->b) && std::isfinite(color->a));
    }

    namespace
    {
        auto Apply(ResolvedStyle& result, const Style& style, bool local = true) -> void
        {
            result.cornerRadius = style.cornerRadius.value_or(result.cornerRadius);
            result.borderWidth = style.borderWidth.value_or(result.borderWidth);
            result.fontSize = style.fontSize.value_or(result.fontSize);

            if (local)
            {
                result.padding = style.padding.value_or(result.padding);
                result.captionAlign = style.captionAlign.value_or(result.captionAlign);
            }
        }

        auto Apply(ResolvedPalette& result, const Palette& palette) -> void
        {
            result.surface = palette.surface.value_or(result.surface);
            result.background = palette.background.value_or(result.background);
            result.foreground = palette.foreground.value_or(result.foreground);
            result.accent = palette.accent.value_or(result.accent);
            result.accentForeground = palette.accentForeground.value_or(result.accentForeground);
            result.border = palette.border.value_or(result.border);
            result.hovered = palette.hovered.value_or(result.hovered);
            result.pressed = palette.pressed.value_or(result.pressed);
            result.disabled = palette.disabled.value_or(result.disabled);
            result.disabledBackground = palette.disabledBackground.value_or(result.disabledBackground);
            result.focus = palette.focus.value_or(result.focus);
        }

        auto Matches(const auto& rules, std::optional<PaintKind> kind, auto& result) -> void
        {
            if (kind)
            {
                if (const auto it = rules.find(*kind); it != std::end(rules))
                {
                    Apply(result, it->second);
                }
            }
        }

        auto SuppliesTheme(const Record& record) -> bool
        {
            const auto& data = record.data;
            // Panels and buttons supply their resolved caption colors to nested
            // labels, even if all their own settings came from farther up the tree.
            return record.kind == PaintKind::Panel || record.kind == PaintKind::Button || record.kind == PaintKind::Toggle || data.style != Style{}
                   || data.palette != Palette{} || !std::empty(data.stylesByKind) || !std::empty(data.palettesByKind);
        }

        auto ValidStyle(const Style& style) -> bool
        {
            const auto length = [](auto dimension) { return !dimension || (std::isfinite(*dimension) && *dimension >= 0); };
            return length(style.borderWidth) && length(style.cornerRadius) && length(style.fontSize) && style.fontSize != 0
                   && (!style.padding || Valid(*style.padding)) && (!style.captionAlign || *style.captionAlign <= Align::End);
        }

        auto ValidPalette(const Palette& palette) -> bool
        {
            const auto& [surface, background, foreground, accent, accentForeground, border, hovered, pressed, disabled, disabledBackground, focus] =
                palette;
            return std::ranges::all_of(
                std::array{surface, background, foreground, accent, accentForeground, border, hovered, pressed, disabled, disabledBackground, focus},
                ValidColor);
        }

        auto AssignName(ControlInfo& data, ChoiceItem* item, std::string_view value) -> void
        {
            if (item != nullptr)
            {
                item->name = value;
                return;
            }

            data.name = value;
            std::visit(
                [&](auto& control)
                {
                    if constexpr (requires { control.name; })
                    {
                        control.name = data.name;
                    }
                },
                data.value);
        }

        auto SetRule(auto& rules, PaintKind kind, const auto& rule) -> bool
        {
            using Rule = std::remove_cvref_t<decltype(rule)>;

            if (rule == Rule{})
            {
                return rules.erase(kind) != 0;
            }

            auto& local = rules[kind];

            if (local == rule)
            {
                return false;
            }

            local = rule;
            return true;
        }
    }

    auto Record::text(Target target) const -> std::string_view
    {
        if (target.item)
        {
            return choices()->items[*target.item].text;
        }

        return std::visit(
            [](const auto& item) -> std::string_view
            {
                if constexpr (requires { item.text; })
                {
                    return item.text;
                }
                else
                {
                    return {};
                }
            },
            data.value);
    }

    auto Record::name(Target target) const -> std::string_view
    {
        const auto& explicitName = target.item ? choices()->items[*target.item].name : data.name;
        return std::empty(explicitName) ? text(target) : std::string_view{explicitName};
    }

    auto Record::checked(Target target) const -> bool
    {
        if (target.item)
        {
            return choices()->selected == target.item;
        }

        const auto* toggle = std::get_if<Toggle>(&data.value);
        return (toggle != nullptr) && toggle->checked;
    }

    auto Record::colors(Target target) const -> ResolvedPalette
    {
        auto result = palette;

        if (target.item)
        {
            Apply(result, data.itemPalettes[*target.item]);
        }

        return result;
    }

    auto Registry::inherit(Record & record, std::vector<ControlId> & ancestors) const -> void
    {
        auto& data = record.data;
        data.effectiveFlags = data.flags;

        if (data.parent)
        {
            const auto& parent = at(*data.parent);
            data.effectiveFlags.set(parent.data.effectiveFlags);
            record.themeParent = SuppliesTheme(parent) ? data.parent : parent.themeParent;
        }

        // The pending descendants and the current control's ancestors are disjoint.
        // Both fit in the work buffer reserved during insertion.
        const auto first = std::size(ancestors);

        for (auto next = record.themeParent; next; next = at(*next).themeParent)
        {
            ancestors.push_back(*next);
        }

        ResolvedStyle style;
        style.fontSize = defaultSize;
        ResolvedPalette palette;
        const auto kind = record.kind;

        if (kind == PaintKind::Label)
        {
            style.captionAlign = Align::Start;
        }

        for (auto parent : std::span{ancestors}.subspan(first) | std::views::reverse)
        {
            const auto& source = at(parent);
            Apply(style, source.data.style, false);
            Apply(palette, source.data.palette);

            if (kind == PaintKind::Label)
            {
                if (source.kind == PaintKind::Panel)
                {
                    palette.foreground = source.palette.foreground;
                }
                else if (source.kind == PaintKind::Toggle || source.kind == PaintKind::Button)
                {
                    palette.foreground = source.palette.foreground;
                    style.fontSize = source.style.fontSize;
                }
            }

            Matches(source.data.stylesByKind, kind, style);
            Matches(source.data.palettesByKind, kind, palette);
        }

        ancestors.resize(first);
        Matches(data.stylesByKind, kind, style);
        Matches(data.palettesByKind, kind, palette);
        Apply(style, data.style);
        Apply(palette, data.palette);

        record.style = style;
        record.palette = palette;
    }

    auto Registry::resolve(ControlId id) -> void
    {
        paintPending = true;
        themeWork.push_back(id);

        while (!std::empty(themeWork))
        {
            const auto child = themeWork.back();
            themeWork.pop_back();
            auto& record = at(child);
            const auto prior = record.style;
            inherit(record, themeWork);

            if (prior.fontSize != record.style.fontSize || prior.padding != record.style.padding || prior.borderWidth != record.style.borderWidth)
            {
                dirty(child);
            }

            themeWork.insert(std::end(themeWork), std::rbegin(record.children), std::rend(record.children));
        }
    }

    auto Registry::setFlag(Target target, ControlFlags flag, bool enabled) -> std::expected<void, Error>
    {
        if (auto valid = check(target, flag == ControlFlags::Hidden ? "setVisible" : "setEnabled"); !valid)
        {
            return valid;
        }

        auto& data = at(target.id).data;
        auto& flags = target.item ? std::get<ChoiceGroup>(data.value).items[*target.item].flags : data.flags;

        if (flags.test(flag) == enabled)
        {
            return {};
        }

        if (enabled)
        {
            flags.set(flag);
        }
        else
        {
            flags.reset(flag);
        }

        if (!target.item)
        {
            resolve(target.id);
        }
        else
        {
            paintPending = true;
        }

        if (flag == ControlFlags::Hidden)
        {
            dirty(target.id);
        }

        cancelUnavailable();
        return {};
    }

    auto Controls::setEnabled(Target target, bool enabled) -> std::expected<void, Error>
    {
        return state_->setFlag(target, ControlFlags::Disabled, !enabled);
    }

    auto Controls::setVisible(Target target, bool visible) -> std::expected<void, Error>
    {
        return state_->setFlag(target, ControlFlags::Hidden, !visible);
    }

    auto Registry::changeText(Target target, std::string_view value, bool name) -> std::expected<void, Error>
    {
        const std::string_view operation = name ? "setName" : "setText";

        if (auto valid = check(target, operation); !valid)
        {
            return valid;
        }

        auto& entry = at(target.id);
        auto& data = entry.data;

        if (!name && !target.item && entry.kind != PaintKind::Button && entry.kind != PaintKind::Label && entry.kind != PaintKind::Toggle)
        {
            return Invalid(operation, "requires a captioned control or item");
        }

        auto* item = target.item ? &std::get<ChoiceGroup>(data.value).items[*target.item] : nullptr;
        const auto& currentName = (item != nullptr) ? item->name : data.name;
        const auto current = entry.text(target);
        const auto newName = name ? value : std::string_view{currentName};
        const auto newText = name ? current : value;

        if (entry.interactive() && std::empty(newText) && (std::empty(newName) || ((item != nullptr) && !item->swatch)))
        {
            return Invalid(operation, "would leave a control or item without its required caption or name");
        }

        if (name)
        {
            if (currentName != value)
            {
                AssignName(data, item, value);
            }

            return {};
        }

        if (current == value)
        {
            return {};
        }

        auto metrics = prototype.text.measure(std::empty(value) ? std::string_view{" "} : value);

        if (!metrics)
        {
            return std::unexpected{std::move(metrics.error())};
        }

        if (item != nullptr)
        {
            item->text = value;
        }
        else
        {
            std::visit(
                [&](auto& control)
                {
                    if constexpr (requires { control.text; })
                    {
                        control.text = value;
                    }
                },
                data.value);
        }

        if (std::empty(value))
        {
            metrics->width = 0;
        }

        auto& leaf = part(target);
        leaf.metrics = *metrics;
        leaf.dirty = leaf.stale = true;
        dirty(target.id);
        return {};
    }

    auto Controls::setText(Target target, std::string_view text) -> std::expected<void, Error>
    {
        return state_->changeText(target, text, false);
    }

    auto Controls::setName(Target target, std::string_view name) -> std::expected<void, Error>
    {
        return state_->changeText(target, name, true);
    }

    auto Controls::setItem(ControlId id, std::size_t index, ChoiceItem item) -> std::expected<void, Error>
    {
        const Target target{.id = id, .item = index};

        if (auto valid = state_->check(target, "setItem"); !valid)
        {
            return valid;
        }

        if ((std::empty(item.text) && (std::empty(item.name) || !item.swatch)) || !ValidColor(item.swatch))
        {
            return Invalid("setItem", "requires a caption or named swatch");
        }

        auto& prior = std::get<ChoiceGroup>(state_->at(id).data.value).items[index];

        if (prior == item)
        {
            return {};
        }

        auto& leaf = state_->part(target);
        const bool changed = prior.text != item.text || prior.swatch != item.swatch;

        if (prior.text != item.text)
        {
            auto metrics = state_->prototype.text.measure(std::empty(item.text) ? std::string_view{" "} : std::string_view{item.text});

            if (!metrics)
            {
                return std::unexpected{std::move(metrics.error())};
            }

            leaf.metrics = *metrics;

            if (std::empty(item.text))
            {
                leaf.metrics.width = 0;
            }
        }

        if (changed)
        {
            leaf.dirty = leaf.stale = true;
        }

        if (changed || prior.flags.test(ControlFlags::Hidden) != item.flags.test(ControlFlags::Hidden))
        {
            state_->dirty(id);
        }

        prior = std::move(item);
        state_->paintPending = true;
        state_->cancelUnavailable();
        return {};
    }

    auto Controls::setChecked(ControlId id, bool checked) -> std::expected<void, Error>
    {
        if (auto valid = state_->check(id, "setChecked"); !valid)
        {
            return valid;
        }

        auto* toggle = std::get_if<Toggle>(&state_->at(id).data.value);

        if (toggle == nullptr)
        {
            return Invalid("setChecked", "requires a toggle");
        }

        if (toggle->checked != checked)
        {
            toggle->checked = checked;
            state_->paintPending = true;
        }

        return {};
    }

    auto Controls::setSelected(ControlId id, std::optional<std::size_t> index) -> std::expected<void, Error>
    {
        if (auto valid = state_->check(id, "setSelected"); !valid)
        {
            return valid;
        }

        auto* group = std::get_if<ChoiceGroup>(&state_->at(id).data.value);

        if ((group == nullptr) || (index && *index >= std::size(group->items)))
        {
            return Invalid("setSelected", "requires a selector and an in-range selection");
        }

        if (group->selected != index)
        {
            group->selected = index;
            state_->paintPending = true;

            if (group->mode == ChoiceMode::Radio && state_->input.focused && state_->input.focused->id == id)
            {
                state_->selectionFocus = index ? std::optional{Target{.id = id, .item = index}} : std::nullopt;
            }
        }

        return {};
    }

    auto Controls::setStyle(ControlId id, Style style) -> std::expected<void, Error>
    {
        if (auto valid = state_->check(id, "setStyle"); !valid)
        {
            return valid;
        }

        if (!ValidStyle(style))
        {
            return Invalid("setStyle", "requires valid dimensions and alignment");
        }

        auto& prior = state_->at(id).data.style;

        if (prior != style)
        {
            prior = style;
            state_->resolve(id);
        }

        return {};
    }

    auto Controls::setStyle(ControlId id, PaintKind kind, Style style) -> std::expected<void, Error>
    {
        if (auto valid = state_->check(id, "setStyle"); !valid)
        {
            return valid;
        }

        if (!ValidStyle(style) || kind > PaintKind::ChoiceItem)
        {
            return Invalid("setStyle", "requires a valid style and control kind");
        }

        if (SetRule(state_->at(id).data.stylesByKind, kind, style))
        {
            state_->resolve(id);
        }

        return {};
    }

    auto Controls::style(ControlId id) const -> std::expected<ResolvedStyle, Error>
    {
        if (auto valid = state_->check(id, "style", false); !valid)
        {
            return std::unexpected{std::move(valid.error())};
        }

        return state_->at(id).style;
    }

    auto Controls::setPalette(Target target, Palette palette) -> std::expected<void, Error>
    {
        if (auto valid = state_->check(target, "setPalette"); !valid)
        {
            return valid;
        }

        if (!ValidPalette(palette))
        {
            return Invalid("setPalette", "requires finite colors");
        }

        auto& data = state_->at(target.id).data;

        if (target.item)
        {
            auto& prior = data.itemPalettes[*target.item];

            if (prior != palette)
            {
                prior = palette;
                state_->paintPending = true;
            }
        }
        else if (data.palette != palette)
        {
            data.palette = palette;
            state_->resolve(target.id);
        }

        return {};
    }

    auto Controls::setPalette(ControlId id, PaintKind kind, Palette palette) -> std::expected<void, Error>
    {
        if (auto valid = state_->check(id, "setPalette"); !valid)
        {
            return valid;
        }

        if (!ValidPalette(palette) || kind > PaintKind::ChoiceItem)
        {
            return Invalid("setPalette", "requires finite colors and a valid control kind");
        }

        if (SetRule(state_->at(id).data.palettesByKind, kind, palette))
        {
            state_->resolve(id);
        }

        return {};
    }

    auto Controls::palette(Target target) const -> std::expected<ResolvedPalette, Error>
    {
        if (auto valid = state_->check(target, "palette", false); !valid)
        {
            return std::unexpected{std::move(valid.error())};
        }

        return state_->at(target.id).colors(target);
    }

    auto Controls::setPainter(ControlId id, ControlPainter painter) -> std::expected<void, Error>
    {
        if (auto valid = state_->check(id, "setPainter"); !valid)
        {
            return valid;
        }

        auto& record = state_->at(id);

        if (!record.kind)
        {
            return Invalid("setPainter", "a transparent group has no drawing");
        }

        record.painter = std::move(painter);
        record.data.customPainter = bool(record.painter);
        return invalidate(id);
    }

    auto Controls::invalidate(ControlId id) -> std::expected<void, Error>
    {
        if (auto valid = state_->check(id, "invalidate"); !valid)
        {
            return valid;
        }

        for (auto& leaf : state_->at(id).parts)
        {
            leaf.dirty = true;
        }

        state_->paintPending = true;
        return {};
    }
}
