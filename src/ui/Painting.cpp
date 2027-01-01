module fungl.ui;

import std;
import fungl;
import fungl.scene;
import :registry;

extern "C++" namespace fungl::ui
{
    namespace
    {
        struct RejectedPaint
        {
            Error error;
        };

        template <typename F>
        struct Drawing
        {
            F draw;
        };

        auto DrawPart(Registry& registry, DrawList& list, const ControlPainter& painter, const PaintContext& context) -> void
        {
            if (!painter)
            {
                context.drawDefault(list);
                return;
            }

            const CallbackGuard guard{registry};
            const auto before = detail::SceneQueries::picking(registry.scene);
            painter(list, context);

            // The capture itself updates the scene after this callback. A scene edit
            // inside it can also change the mapping of a target we already painted.
            if (detail::SceneQueries::picking(registry.scene) != before)
            {
                registry.paintPending = true;
            }

            if (registry.callbackError)
            {
                // Leave the previous capture intact even for a void reentrant operation.
                throw RejectedPaint{std::move(*registry.callbackError)};
            }
        }

        auto LabelColor(const Registry& registry, const Record& entry) -> Color
        {
            const auto overridden = [](const ControlInfo& info)
            {
                const auto it = info.palettesByKind.find(PaintKind::Label);
                return it != std::end(info.palettesByKind) && it->second.foreground;
            };

            if (!entry.data.palette.foreground && !overridden(entry.data))
            {
                for (auto next = entry.themeParent; next; next = registry.at(*next).themeParent)
                {
                    const auto& parent = registry.at(*next);

                    if (overridden(parent.data) || parent.kind == PaintKind::Panel)
                    {
                        break;
                    }

                    if (parent.kind == PaintKind::Toggle || parent.kind == PaintKind::Button)
                    {
                        return parent.checked(parent.id) ? parent.palette.accentForeground : parent.palette.foreground;
                    }

                    if (parent.data.palette.foreground)
                    {
                        break;
                    }
                }
            }

            return entry.palette.foreground;
        }

        auto Inputs(const PaintContext& context, Point extent, bool custom) -> Painted
        {
            Painted result{.canvas = context.size,
                           .extent = extent,
                           .scale = context.rasterScale,
                           .state = context.state,
                           .style = context.style,
                           .palette = context.palette};

            if (!custom)
            {
                // A surface change does not invalidate the buttons on top of it.
                if (context.kind == PaintKind::Panel)
                {
                    result.palette = {.surface = context.palette.surface, .border = context.palette.border};
                    result.state.reset();
                }
                else if (context.kind == PaintKind::Label)
                {
                    result.palette = {.foreground = context.captionColor()};
                }
                else
                {
                    result.palette.surface = {};
                }
            }

            return result;
        }

        auto ShowDrawing(Registry& registry, Record& record, bool show) -> std::expected<void, Error>
        {
            if (auto result = registry.scene.setVisible(record.body, show); !result)
            {
                return result;
            }

            for (const auto& leaf : record.parts)
            {
                if (auto result = registry.scene.setVisible(leaf.drawing, show && !leaf.box.empty()); !result)
                {
                    return result;
                }
            }

            record.suppressed = !show;
            return {};
        }

        auto Outdated(const Registry& registry, const Part& leaf) -> bool
        {
            if (leaf.stale || !leaf.painted)
            {
                return true;
            }

            const auto state = registry.state(leaf.target);

            constexpr std::array flags{ControlState::Checked, ControlState::Disabled, ControlState::Pressed};
            const auto previous = leaf.painted->state;
            return std::ranges::any_of(flags, [&](ControlState flag) { return previous.test(flag) != state.test(flag); });
        }

        // A failed repaint may retain the previous capture only if its content and state still apply.
        [[nodiscard]] auto PaintParts(Registry& registry, Record& record, const View& view, SyncReport& report) -> std::expected<bool, Error>
        {
            const auto id = record.id;
            bool stale = false;

            for (auto& leaf : record.parts)
            {
                if (leaf.box.empty())
                {
                    continue;
                }

                auto mapping = registry.scene.viewMapping(leaf.drawing, view.mapping);

                if (!mapping)
                {
                    return std::unexpected{std::move(mapping.error())};
                }

                const auto matrix = mapping->windowTransform(view.size);

                if (!matrix.inverse())
                {
                    continue;
                }

                const float scale = view.pixelDensity * std::max(std::hypot(matrix.xx, matrix.yx), std::hypot(matrix.xy, matrix.yy));
                stale |= Outdated(registry, leaf);
                auto result = registry.paintPart(record, leaf, scale);

                if (record.data.customPainter && !registry.contains(id))
                {
                    registry.layoutReady = false;
                    registry.pending = true;
                    registry.cancelUnavailable();
                    return Invalid("sync", "a painter removed its scene branch");
                }

                if (!result)
                {
                    report.failures.push_back(
                        {.target = leaf.target, .name = std::string{record.name(leaf.target)}, .error = std::move(result.error())});
                }
            }

            return stale;
        }
    }

    auto Registry::state(Target target) const -> EnumFlags<ControlState>
    {
        EnumFlags<ControlState> result;
        const auto& entry = at(target.id);

        if (entry.flags(target).test(ControlFlags::Disabled))
        {
            result.set(ControlState::Disabled);
        }

        if (entry.checked(target))
        {
            result.set(ControlState::Checked);
        }

        if (input.hovered == target)
        {
            result.set(ControlState::Hovered);
        }

        if (input.focused == target)
        {
            result.set(ControlState::Focused);
        }

        if (input.pressed == target && input.armed)
        {
            result.set(ControlState::Pressed);
        }

        return result;
    }

    auto Registry::paintPart(Record & entry, Part & leaf, float rasterScale) -> std::expected<void, Error>
    {
        if (!entry.kind)
        {
            return Invalid("sync", "requires a paintable control");
        }

        const auto target = leaf.target;
        const auto& box = leaf.box;
        const Point extent{.x = box.right - box.left, .y = box.bottom - box.top};
        const auto units = [](float length) { return std::max(1, static_cast<int>(std::round(length))); };
        auto palette = entry.colors(target);

        if (entry.kind == PaintKind::Label)
        {
            palette.foreground = LabelColor(*this, entry);
        }

        const PaintContext context{.target = target,
                                   .kind = *entry.kind,
                                   .text = entry.text(target),
                                   .swatch = target.item ? entry.choices()->items[*target.item].swatch : std::nullopt,
                                   .state = state(target),
                                   .size = {.width = units(extent.x), .height = units(extent.y)},
                                   .rasterScale = rasterScale,
                                   .style = entry.style,
                                   .palette = palette,
                                   .caption = &leaf.caption};
        const auto inputs = Inputs(context, extent, entry.data.customPainter);

        if (!leaf.dirty && leaf.painted == inputs)
        {
            leaf.stale = false;
            return {};
        }

        leaf.dirty = true;

        try
        {
            const auto capture = [&](DrawList& list) { DrawPart(*this, list, entry.painter, context); };

            if (auto result = scene.update(leaf.drawing, Drawing{capture}); !result)
            {
                return result;
            }
        }
        catch (RejectedPaint& rejected)
        {
            return std::unexpected{std::move(rejected.error)};
        }
        catch (const std::exception& error)
        {
            return Invalid("sync", std::format("painter threw: {}", error.what()));
        }
        catch (...)
        {
            return Invalid("sync", "painter threw an exception");
        }

        leaf.painted = inputs;
        leaf.stale = leaf.dirty = false;
        return {};
    }

    auto PaintPass::matches(detail::SceneVersion revision, const View& current, const Interaction& state) const -> bool
    {
        return scene == revision && view.size == current.size && view.pixelDensity == current.pixelDensity && view.scale == current.scale
               && input.hovered == state.hovered && input.focused == state.focused && input.pressed == state.pressed && input.armed == state.armed
               && view.mapping == current.mapping;
    }

    auto Registry::paint(const View& view) -> std::expected<SyncReport, Error>
    {
        SyncReport report{.failures = {}, .unplaced = unplaced};

        // Layout and input revalidation still run on every sync. Only bypass the
        // per-target mapping and paint comparisons after a complete, stable pass.
        if (!paintPending && lastPaint && lastPaint->matches(detail::SceneQueries::picking(scene), view, input))
        {
            return report;
        }

        // Leave no reusable result on an early return or exception. Edits during
        // capture can mark the next pass pending independently of the current one.
        lastPaint.reset();
        paintPending = false;
        bool revalidate = false;

        for (auto id : order)
        {
            auto& record = at(id);

            if (!record.placed || !record.kind || !contains(id))
            {
                continue;
            }

            auto info = scene.node(record.branch);

            if (!info || !info->effectivelyVisible)
            {
                continue;
            }

            const auto previous = std::size(report.failures);
            auto stale = PaintParts(*this, record, view, report);

            if (!stale)
            {
                return std::unexpected{std::move(stale.error())};
            }

            const bool failed = std::size(report.failures) != previous;
            revalidate |= record.failed != failed;
            record.failed = failed;

            if (failed)
            {
                cancelUnavailable();
            }

            const bool suppress = failed && (*stale || record.suppressed);

            if (suppress != record.suppressed)
            {
                if (auto result = ShowDrawing(*this, record, !suppress); !result)
                {
                    return std::unexpected{std::move(result.error())};
                }
            }
        }

        if (revalidate)
        {
            if (auto result = recheck(view, true); !result)
            {
                return std::unexpected{std::move(result.error())};
            }
        }
        else if (!paintPending && !pending && std::empty(report.failures))
        {
            lastPaint = PaintPass{.scene = detail::SceneQueries::picking(scene), .view = view, .input = input};
        }

        return report;
    }

    auto Controls::sync(const View& view) -> std::expected<SyncReport, Error>
    {
        if (auto valid = state_->checking("sync"); !valid)
        {
            return std::unexpected{std::move(valid.error())};
        }

        if (auto placed = layout(view); !placed)
        {
            return std::unexpected{std::move(placed.error())};
        }

        auto report = state_->paint(view);

        if (!report)
        {
            state_->cancelPress();
        }

        return report;
    }
}
