module fungl.ui;

import std;
import fungl;
import fungl.scene;
import :registry;

extern "C++" namespace fungl::ui
{
    namespace
    {
        constexpr float Unlimited = std::numeric_limits<float>::max();

        auto Length(float x) -> bool
        {
            return std::isfinite(x) && x >= 0;
        }

        auto Extent(Bounds box) -> Point
        {
            return {.x = box.right - box.left, .y = box.bottom - box.top};
        }

        auto Translate(Bounds box, Point origin) -> Bounds
        {
            if (box.empty())
            {
                return {};
            }

            return {.left = box.left + origin.x, .top = box.top + origin.y, .right = box.right + origin.x, .bottom = box.bottom + origin.y};
        }

        auto Max(Point a, Point b) -> Point
        {
            return {.x = std::max(a.x, b.x), .y = std::max(a.y, b.y)};
        }

        struct Flow
        {
            explicit Flow(const Layout& layout)
            {
                std::visit(
                    [&](const auto& value)
                    {
                        padding = value.padding;
                        spacing = value.spacing;

                        if constexpr (requires { value.columns; })
                        {
                            columns = value.columns;
                        }
                        else
                        {
                            vertical = std::holds_alternative<Column>(layout);
                            main = value.main;
                            cross = value.cross;
                        }
                    },
                    layout);
            }

            Padding padding;
            float spacing{};
            std::size_t columns{};
            bool vertical{};
            Align main{};
            std::optional<Align> cross;

            [[nodiscard]] auto inner(Point size, float border = 0) const -> Bounds
            {
                return {.left = padding.left + border,
                        .top = padding.top + border,
                        .right = size.x - padding.right - border,
                        .bottom = size.y - padding.bottom - border};
            }

            [[nodiscard]] auto required(const std::vector<Measure>& children, bool equal, Point Measure::* field) const -> Point
            {
                Point size{};
                Point largest{};

                for (const auto& child : children)
                {
                    size += child.*field;
                    largest = Max(largest, child.*field);
                }

                const auto count = std::size(children);

                if (count > 0)
                {
                    if (columns != 0)
                    {
                        const auto rows = 1 + ((count - 1) / columns);
                        size = {.x = (largest.x * static_cast<float>(columns)) + (spacing * static_cast<float>(columns - 1)),
                                .y = (largest.y * static_cast<float>(rows)) + (spacing * static_cast<float>(rows - 1))};
                    }
                    else
                    {
                        if (equal)
                        {
                            size = largest * static_cast<float>(count);
                        }

                        const auto gaps = spacing * static_cast<float>(count - 1);
                        size = vertical ? Point{.x = largest.x, .y = size.y + gaps} : Point{.x = size.x + gaps, .y = largest.y};
                    }
                }

                return size + Point{.x = padding.left + padding.right, .y = padding.top + padding.bottom};
            }
        };

        // A track owns its share of the compression when even the minima and gaps do not fit.
        struct Track
        {
            double length{};
            double minimum{};
            double maximum{};
            double weight{};
            float breadth{};
        };

        struct Reduction
        {
            bool weighted;
            bool compress;

            [[nodiscard]] auto capacity(const Track& track) const -> double
            {
                if (weighted != (track.weight > 0))
                {
                    return 0;
                }

                return compress ? track.length : track.length - track.minimum;
            }
        };

        auto Grow(std::span<Track> tracks, double spare) -> float
        {
            constexpr double tolerance = 1e-8;

            while (spare > 0)
            {
                double weights{};

                for (const auto& track : tracks)
                {
                    if (track.length < track.maximum)
                    {
                        weights += track.weight;
                    }
                }

                if (weights == 0)
                {
                    break;
                }

                const auto previous = spare;

                for (auto& track : tracks)
                {
                    const double extra = std::min(track.maximum - track.length, previous * track.weight / weights);
                    track.length += extra;
                    spare -= extra;
                }

                if (spare >= previous || spare < tolerance)
                {
                    return 0;
                }
            }

            return static_cast<float>(spare);
        }

        auto Distribute(std::span<Track> tracks, double available, double& spacing) -> float
        {
            const auto gapCount = static_cast<double>(std::size(tracks) - 1);
            double spare = available - (gapCount * spacing);

            for (const auto& track : tracks)
            {
                spare -= track.length;
            }

            if (spare >= 0)
            {
                return Grow(tracks, spare);
            }

            // First shrink toward the minima. Only compress below them if the row still overflows.
            for (const bool compress : {false, true})
            {
                for (const bool weighted : {true, false})
                {
                    if (spare >= 0)
                    {
                        return static_cast<float>(spare);
                    }

                    const bool shrinkGaps = compress && !weighted;
                    const Reduction reduction{.weighted = weighted, .compress = compress};
                    double room = shrinkGaps ? gapCount * spacing : 0;

                    for (const auto& track : tracks)
                    {
                        room += reduction.capacity(track);
                    }

                    if (room <= 0)
                    {
                        continue;
                    }

                    const auto fraction = std::min(1.0, -spare / room);

                    for (auto& track : tracks)
                    {
                        track.length -= fraction * reduction.capacity(track);
                    }

                    if (shrinkGaps)
                    {
                        spacing *= 1 - fraction;
                    }

                    spare += room * fraction;
                }
            }

            return 0;
        }

        struct CellAxis
        {
            std::size_t count;
            double minimum;
        };

        auto Divide(double start, double end, double gap, CellAxis axis)
        {
            const auto n = static_cast<double>(axis.count);
            const double requested = (n * axis.minimum) + ((n - 1) * gap);
            const double span = end - start;

            if (requested > span)
            {
                gap *= span / requested;
            }

            const auto step = (span + gap) / n;
            return [=](std::size_t index) -> std::pair<float, float>
            {
                const auto left = start + (step * static_cast<double>(index));
                const auto right = index + 1 == axis.count ? end : start + (step * static_cast<double>(index + 1)) - gap;
                return {static_cast<float>(left), static_cast<float>(right)};
            };
        }

        auto Cells(const Flow& flow, Bounds box, std::size_t count, Point minimum, auto assign) -> void
        {
            if (count == 0)
            {
                return;
            }

            const auto linear = flow.vertical ? 1UZ : count;
            const auto columns = flow.columns != 0 ? flow.columns : linear;
            const auto rows = 1 + ((count - 1) / columns);
            const auto horizontal = Divide(box.left, box.right, flow.spacing, {.count = columns, .minimum = minimum.x});
            const auto vertical = Divide(box.top, box.bottom, flow.spacing, {.count = rows, .minimum = minimum.y});

            for (auto i : std::views::iota(0UZ, count))
            {
                const auto [left, right] = horizontal(i % columns);
                const auto [top, bottom] = vertical(i / columns);
                assign(i, box.empty() ? Bounds{} : Bounds{.left = left, .top = top, .right = right, .bottom = bottom});
            }
        }

        auto Assign(Record& child, Bounds box) -> void
        {
            if (child.box != box)
            {
                child.needsArrange |= Extent(child.box) != Extent(box);
                child.needsPlacement = true;
                child.box = box;
            }
        }

        auto Linear(const Flow& flow, Bounds box, const std::vector<Record*>& children) -> void
        {
            if (std::empty(children))
            {
                return;
            }

            const bool vertical = flow.vertical;
            const auto main = vertical ? &Point::y : &Point::x;
            const auto cross = vertical ? &Point::x : &Point::y;
            const auto extent = Extent(box);
            const auto available = extent.*main;
            const auto breadth = extent.*cross;
            std::vector<Track> tracks;
            tracks.reserve(std::size(children));

            for (const auto* child : children)
            {
                const auto& policy = child->data.sizePolicy;
                const auto& length = vertical ? policy.height : policy.width;
                const auto& width = vertical ? policy.width : policy.height;
                const auto& size = child->measured;
                const float desired = (!flow.cross || width.weight > 0) ? width.maximum.value_or(Unlimited) : size.preferred.*cross;
                tracks.push_back({.length = size.preferred.*main,
                                  .minimum = size.minimum.*main,
                                  .maximum = length.maximum.value_or(Unlimited),
                                  .weight = length.weight,
                                  .breadth = std::min(breadth, desired)});
            }

            double gap = flow.spacing;
            const float remaining = Distribute(tracks, available, gap);
            double start = (vertical ? box.top : box.left) + Offset(flow.main, remaining);
            const float limit = vertical ? box.bottom : box.right;

            for (auto&& [child, track] : std::views::zip(children, tracks))
            {
                const float side = (vertical ? box.left : box.top) + Offset(flow.cross.value_or(Align::Center), breadth - track.breadth);
                const auto first = static_cast<float>(start);
                start += track.length;
                const float end = child == children.back() && remaining == 0 ? limit : static_cast<float>(start);
                Assign(*child, vertical ? Bounds{.left = side, .top = first, .right = side + track.breadth, .bottom = end}
                                        : Bounds{.left = first, .top = side, .right = end, .bottom = side + track.breadth});
                start += gap;
            }
        }

        auto CaptionSize(const Record& record, const Part& leaf, PaintKind kind, int dots) -> Measure
        {
            const auto& style = record.style;
            const auto& padding = style.padding;
            const auto border = 2 * Reserved(kind, style.borderWidth);
            const auto scale = style.fontSize / leaf.caption.baseSize;
            const auto height = static_cast<float>(leaf.metrics.height) * scale;
            const auto width = leaf.target.item && leaf.metrics.width == 0 ? height : static_cast<float>(leaf.metrics.width) * scale;
            const Point inset{.x = padding.left + padding.right + border, .y = padding.top + padding.bottom + border};
            return {.minimum = Point{.x = std::min(width, static_cast<float>(dots) * scale), .y = height} + inset,
                    .preferred = Point{.x = width, .y = height} + inset};
        }

        struct HitBox
        {
            Bounds box;

            auto draw(DrawList& list) const -> void
            {
                constexpr Color invisible{.a = 0};
                const Point a{.x = box.left, .y = box.top};
                const Point b{.x = box.right, .y = box.top};
                const Point c{.x = box.right, .y = box.bottom};
                const Point d{.x = box.left, .y = box.bottom};
                list.draw(Triangle{a, b, c, invisible});
                list.draw(Triangle{a, c, d, invisible});
            }
        };

        auto ManagedParent(const Registry& registry, const Record& entry) -> std::optional<ControlId>
        {
            const auto parent = entry.data.parent;

            if (parent && !entry.data.sceneParent && registry.at(*parent).data.layout)
            {
                return parent;
            }

            return {};
        }

        auto InvalidateParent(Registry& registry, const Record& entry) -> void
        {
            if (auto parent = ManagedParent(registry, entry))
            {
                auto& container = registry.at(*parent);
                container.needsMeasure = container.needsArrange = true;
            }
        }

        auto BoundsStale(const Registry& registry, ControlId id) -> bool
        {
            for (;;)
            {
                const auto& entry = registry.at(id);

                if (entry.boundsStale || entry.layoutHidden != entry.data.effectiveFlags.test(ControlFlags::Hidden))
                {
                    return true;
                }

                // An attached branch inherits hidden flags but takes its origin from its host.
                if (!entry.data.parent || entry.data.sceneParent)
                {
                    return false;
                }

                id = *entry.data.parent;
            }
        }

        auto MeasurePending(Registry& registry) -> void
        {
            for (auto id : registry.order | std::views::reverse)
            {
                auto& entry = registry.at(id);

                if (!entry.needsMeasure)
                {
                    continue;
                }

                const auto measured = registry.measure(entry);
                entry.needsMeasure = false;

                if (measured != entry.measured)
                {
                    entry.measured = measured;
                    InvalidateParent(registry, entry);
                }
            }
        }

        auto PlacePart(scene::Scene& scene, Part& leaf, Bounds assigned, bool suppressed) -> std::expected<void, Error>
        {
            if (leaf.box == assigned)
            {
                return {};
            }

            const auto extent = Extent(assigned);
            const auto canvas = [](float length) { return std::max(1.0F, std::round(length)); };
            const Point fit{.x = extent.x / canvas(extent.x), .y = extent.y / canvas(extent.y)};
            const Transform2D pose{.xx = fit.x, .yy = fit.y, .tx = assigned.left, .ty = assigned.top};

            if (auto result = scene.update(leaf.hit, HitBox{assigned}); !result)
            {
                return result;
            }

            if (auto result = scene.setTransform(leaf.drawing, pose); !result)
            {
                return result;
            }

            if (auto result = scene.setVisible(leaf.drawing, !assigned.empty() && !suppressed); !result)
            {
                return result;
            }

            leaf.caption.fit = fit;
            leaf.box = assigned;
            leaf.stale = true;
            return {};
        }

        auto PlaceContents(Registry& registry, Record& entry) -> std::expected<void, Error>
        {
            const auto box = entry.box;
            const Point origin{.x = box.left, .y = box.top};

            if (entry.needsPlacement)
            {
                if (auto result = registry.scene.setTransform(entry.body, Transform2D::translation(origin)); !result)
                {
                    return result;
                }
            }

            if (std::empty(entry.parts))
            {
                return {};
            }

            if (entry.choices() == nullptr)
            {
                return PlacePart(registry.scene, entry.parts.front(), box, entry.suppressed);
            }

            const Flow flow{entry.data.itemLayout.value_or(Row{})};
            std::vector<Bounds> boxes(std::size(entry.parts));
            std::vector<std::size_t> visible;
            visible.reserve(std::size(entry.parts));
            Point minimum{};

            for (auto&& [i, leaf] : std::views::zip(std::views::iota(0UZ), entry.parts))
            {
                if (!entry.flags(leaf.target).test(ControlFlags::Hidden))
                {
                    visible.push_back(i);
                    minimum = Max(minimum, CaptionSize(entry, leaf, PaintKind::ChoiceItem, registry.dots.width).minimum);
                }
            }

            Cells(flow, flow.inner(Extent(box)), std::size(visible), minimum,
                  [&](auto i, Bounds cell) { boxes[visible[i]] = Translate(cell, origin); });

            for (auto&& [leaf, assigned] : std::views::zip(entry.parts, boxes))
            {
                if (auto result = PlacePart(registry.scene, leaf, assigned, entry.suppressed); !result)
                {
                    return result;
                }
            }

            return {};
        }

        auto ResolveBox(Registry& registry, Record& entry) -> bool
        {
            const auto& data = entry.data;
            bool show = !data.effectiveFlags.test(ControlFlags::Hidden);
            Point origin{};

            if (data.parent)
            {
                const auto& parent = registry.at(*data.parent);

                if (!data.sceneParent)
                {
                    origin = {.x = parent.absolute.left, .y = parent.absolute.top};
                    show &= parent.placed;
                }

                const bool manual = data.sceneParent || !parent.data.layout;

                if (manual)
                {
                    Assign(entry, data.manualBounds.value_or(Bounds{}));
                }

                if (manual && !data.manualBounds)
                {
                    // A transparent group without a layout inherits its parent's origin.
                    if (show && (entry.kind || data.layout))
                    {
                        registry.unplaced.push_back(entry.id);
                        show = false;
                    }
                }
                else
                {
                    show &= !entry.box.empty();
                }
            }

            entry.absolute = show ? Translate(entry.box, origin) : Bounds{};

            if (show && entry.box.empty())
            {
                entry.absolute = {.left = origin.x, .top = origin.y, .right = origin.x, .bottom = origin.y};
            }

            return show;
        }

        auto Place(Registry& registry, Record& entry) -> std::expected<void, Error>
        {
            const bool show = ResolveBox(registry, entry);

            if (!Valid(entry.box))
            {
                return Invalid("layout", "calculated an invalid control box");
            }

            if (entry.placed != show && registry.scene.contains(entry.branch))
            {
                if (auto result = registry.scene.setVisible(entry.branch, show); !result)
                {
                    return result;
                }

                entry.needsArrange = true;
            }

            entry.placed = show;

            // Ancestor translation changes absolute bounds, but leaves local boxes and hits intact.
            if (!show || (!entry.needsArrange && !entry.needsPlacement))
            {
                return {};
            }

            if (entry.needsArrange)
            {
                if (auto result = registry.arrange(entry); !result)
                {
                    return result;
                }
            }

            if (entry.data.parent)
            {
                if (auto result = PlaceContents(registry, entry); !result)
                {
                    return result;
                }
            }

            entry.needsArrange = entry.needsPlacement = false;
            return {};
        }
    }

    auto Valid(Padding padding) -> bool
    {
        return Length(padding.left) && Length(padding.right) && Length(padding.top) && Length(padding.bottom);
    }

    auto Valid(const Layout& layout) -> bool
    {
        const Flow flow{layout};
        return Valid(flow.padding) && Length(flow.spacing) && ((flow.columns != 0) || !std::holds_alternative<Grid>(layout))
               && flow.main <= Align::End && (!flow.cross || *flow.cross <= Align::End);
    }

    auto Valid(const SizePolicy& policy) -> bool
    {
        const auto axis = [](const AxisPolicy& item)
        {
            return Length(item.minimum) && Length(item.maximum.value_or(Unlimited)) && Length(item.preferred.value_or(0)) && Length(item.weight)
                   && item.minimum <= item.maximum.value_or(Unlimited);
        };
        return axis(policy.width) && axis(policy.height);
    }

    auto Valid(Bounds box) -> bool
    {
        const auto extent = Extent(box);
        return Length(extent.x) && Length(extent.y) && double{extent.x} <= std::numeric_limits<int>::max()
               && double{extent.y} <= std::numeric_limits<int>::max();
    }

    auto Reserved(PaintKind kind, float width) -> float
    {
        if (kind == PaintKind::Label || width == 0)
        {
            return 0;
        }

        return kind == PaintKind::Panel ? width : width + 2;
    }

    auto Offset(Align align, float space) -> float
    {
        if (align == Align::Center)
        {
            return space / 2;
        }

        return align == Align::Start ? 0 : space;
    }

    auto Registry::dirty(ControlId id) -> void
    {
        pending = true;
        auto& entry = at(id);
        entry.needsMeasure = entry.needsArrange = true;
        InvalidateParent(*this, entry);

        // A measurement change could redistribute siblings up to the first manual boundary.
        while (auto parent = ManagedParent(*this, at(id)))
        {
            id = *parent;
        }

        at(id).boundsStale = true;
    }

    auto Registry::measure(const Record& record) const -> Measure
    {
        Measure result;
        const auto include = [&](const Layout& layout, const std::vector<Measure>& children, bool equal, float border)
        {
            const Flow flow{layout};
            const Point extra{.x = 2 * border, .y = 2 * border};
            result.minimum = Max(result.minimum, flow.required(children, equal, &Measure::minimum) + extra);
            result.preferred = Max(result.preferred, flow.required(children, equal, &Measure::preferred) + extra);
        };

        if (record.choices() != nullptr)
        {
            std::vector<Measure> items;

            for (const auto& leaf : record.parts)
            {
                if (!record.flags(leaf.target).test(ControlFlags::Hidden))
                {
                    items.push_back(CaptionSize(record, leaf, PaintKind::ChoiceItem, dots.width));
                }
            }

            include(record.data.itemLayout.value_or(Row{}), items, true, 0);
        }
        else if (record.kind && record.kind != PaintKind::Panel)
        {
            result = CaptionSize(record, record.parts.front(), *record.kind, dots.width);
        }

        if (record.data.layout)
        {
            std::vector<Measure> children;

            for (const auto id : record.children)
            {
                const auto& child = at(id);

                if (!child.data.sceneParent && !child.data.flags.test(ControlFlags::Hidden))
                {
                    children.push_back(child.measured);
                }
            }

            include(*record.data.layout, children, false,
                    record.kind == PaintKind::Button || record.kind == PaintKind::Toggle ? Reserved(*record.kind, record.style.borderWidth) : 0);
        }

        const auto clamp = [](float& minimum, float& preferred, const AxisPolicy& policy)
        {
            const auto maximum = policy.maximum.value_or(Unlimited);
            minimum = std::clamp(minimum, policy.minimum, maximum);
            preferred = std::clamp(policy.preferred.value_or(preferred), minimum, maximum);
        };
        clamp(result.minimum.x, result.preferred.x, record.data.sizePolicy.width);
        clamp(result.minimum.y, result.preferred.y, record.data.sizePolicy.height);
        return result;
    }

    auto Registry::arrange(Record & record) -> std::expected<void, Error>
    {
        const auto size = Extent(record.box);

        if (record.data.layout)
        {
            const Flow flow{*record.data.layout};
            const float border =
                record.kind == PaintKind::Button || record.kind == PaintKind::Toggle ? Reserved(*record.kind, record.style.borderWidth) : 0;
            const auto area = flow.inner(size, border);
            std::vector<Record*> children;
            Point minimum{};

            for (auto id : record.children)
            {
                auto& child = at(id);

                if (!child.data.sceneParent && !child.data.effectiveFlags.test(ControlFlags::Hidden))
                {
                    if (area.empty())
                    {
                        Assign(child, {});
                    }
                    else
                    {
                        children.push_back(&child);
                        minimum = Max(minimum, child.measured.minimum);
                    }
                }
            }

            if (flow.columns != 0)
            {
                Cells(flow, area, std::size(children), minimum,
                      [&](auto i, Bounds cell)
                      {
                          auto& child = *children[i];
                          const auto& policy = child.data.sizePolicy;
                          const auto span = Extent(cell);
                          const float dx = std::max(0.0F, span.x - policy.width.maximum.value_or(Unlimited)) / 2;
                          const float dy = std::max(0.0F, span.y - policy.height.maximum.value_or(Unlimited)) / 2;
                          const float left = cell.left + dx;
                          const float top = cell.top + dy;
                          // Rounding can carry the far edges of a collapsed child past the near ones.
                          Assign(child,
                                 {.left = left, .top = top, .right = std::max(left, cell.right - dx), .bottom = std::max(top, cell.bottom - dy)});
                      });
            }
            else
            {
                Linear(flow, area, children);
            }
        }

        return {};
    }

    auto Registry::place(const View& view) -> std::expected<void, Error>
    {
        if (callback)
        {
            return Invalid("layout", "cannot run in a callback");
        }

        if (!std::isfinite(view.scale) || view.scale <= 0 || !std::isfinite(view.pixelDensity) || view.pixelDensity <= 0 || view.size.width <= 0
            || view.size.height <= 0)
        {
            return Invalid("layout", "requires positive window dimensions, scale and density");
        }

        prune();
        const auto extent = view.mapping.size();
        const Bounds area{
            .left = 0, .top = 0, .right = static_cast<float>(extent.width) / view.scale, .bottom = static_cast<float>(extent.height) / view.scale};

        if (!Valid(area))
        {
            return Invalid("layout", "the root area is outside the supported range");
        }

        auto& base = records.front();

        if (area != base.box || view.scale != scale)
        {
            Assign(base, area);
            pending = true;
        }

        if (!pending)
        {
            return {};
        }

        layoutReady = false;
        paintPending = true;

        if (scene.contains(base.branch) && scale != view.scale)
        {
            if (auto result = scene.setTransform(base.branch, Transform2D::scaling(view.scale, view.scale)); !result)
            {
                return result;
            }

            scale = view.scale;
        }

        MeasurePending(*this);
        unplaced.clear();

        for (auto id : order)
        {
            auto& entry = at(id);

            if (auto result = Place(*this, entry); !result)
            {
                return result;
            }

            entry.boundsStale = false;
            entry.layoutHidden = entry.data.effectiveFlags.test(ControlFlags::Hidden);
        }

        layoutReady = true;
        pending = false;
        return {};
    }

    auto View::fromWindow(const Window& window) -> std::expected<View, Error>
    {
        auto size = window.size();

        if (!size)
        {
            return std::unexpected{std::move(size.error())};
        }

        auto mapping = window.viewMapping();

        if (!mapping)
        {
            return std::unexpected{std::move(mapping.error())};
        }

        auto density = window.pixelDensity();

        if (!density)
        {
            return std::unexpected{std::move(density.error())};
        }

        auto display = window.displayScale();

        if (!display)
        {
            return std::unexpected{std::move(display.error())};
        }

        return View{.size = *size, .mapping = *mapping, .pixelDensity = *density, .scale = mapping->logicalSize() ? 1.0F : *display / *density};
    }

    auto Controls::setLayout(ControlId id, std::optional<Layout> layout) -> std::expected<void, Error>
    {
        if (auto valid = state_->check(id, "setLayout"); !valid)
        {
            return valid;
        }

        if (layout && !Valid(*layout))
        {
            return Invalid("setLayout", "requires a valid layout");
        }

        auto& data = state_->at(id).data;

        if (data.layout != layout)
        {
            data.layout = layout;
            std::visit(
                [&](auto& control)
                {
                    if constexpr (requires { control.layout; })
                    {
                        control.layout = layout;
                    }
                },
                data.value);
            state_->dirty(id);
        }

        return {};
    }

    auto Controls::setItemLayout(ControlId id, std::optional<Layout> layout) -> std::expected<void, Error>
    {
        if (auto valid = state_->check(id, "setItemLayout"); !valid)
        {
            return valid;
        }

        auto& entry = state_->at(id);

        if ((entry.choices() == nullptr) || (layout && !Valid(*layout)))
        {
            return Invalid("setItemLayout", "requires a choice group and valid layout");
        }

        if (entry.data.itemLayout != layout)
        {
            entry.data.itemLayout = layout;
            state_->dirty(id);
        }

        return {};
    }

    auto Controls::setSizePolicy(ControlId id, SizePolicy policy) -> std::expected<void, Error>
    {
        if (auto valid = state_->check(id, "setSizePolicy"); !valid)
        {
            return valid;
        }

        if (!Valid(policy))
        {
            return Invalid("setSizePolicy", "requires valid nonnegative sizes and weights");
        }

        auto& data = state_->at(id).data;

        if (data.sizePolicy != policy)
        {
            data.sizePolicy = policy;
            state_->dirty(id);
        }

        return {};
    }

    auto Controls::arrange(ControlId id, Bounds box) -> std::expected<void, Error>
    {
        if (auto valid = state_->check(id, "arrange"); !valid)
        {
            return valid;
        }

        auto& data = state_->at(id).data;

        if (!data.parent || (!data.sceneParent && state_->at(*data.parent).data.layout) || !Valid(box))
        {
            return Invalid("arrange", "requires a manual control and a finite, ordered box within canvas limits");
        }

        if (data.manualBounds != box)
        {
            data.manualBounds = box;
            state_->at(id).boundsStale = true;
            state_->pending = true;
        }

        return {};
    }

    auto Controls::bounds(Target target) const -> std::expected<Bounds, Error>
    {
        if (auto valid = state_->check(target, "bounds", false); !valid)
        {
            return std::unexpected{std::move(valid.error())};
        }

        if (!state_->layoutReady || (state_->pending && BoundsStale(*state_, target.id)))
        {
            return Invalid("bounds", "requires a successful layout after geometry edits");
        }

        const auto& entry = state_->at(target.id);

        if (!entry.placed || entry.absolute.empty())
        {
            return Bounds{};
        }

        if (target.item)
        {
            const auto& local = state_->part(target).box;
            return Translate(local, {.x = entry.absolute.left - entry.box.left, .y = entry.absolute.top - entry.box.top});
        }

        return entry.absolute;
    }

    auto Controls::layout(const View& view) -> std::expected<void, Error>
    {
        if (state_->callback)
        {
            return Invalid("layout", "cannot run in a callback");
        }

        auto result = state_->place(view);

        if (result && state_->updates == 0)
        {
            result = state_->recheck(view, true);
        }

        if (!result)
        {
            state_->cancelPress();
        }

        return result;
    }
}
