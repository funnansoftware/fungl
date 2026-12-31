module fungl;

import std;
import :blend_mode;
import :clip_rect;
import :render_ordering;
import :render_slots;
import :render_snapshot;
import :resolved_state;
import :scene_views;
import :shader_binding;
import :material_run;
import :transform_2d;
import :view_schedule;

namespace fungl
{
    struct RenderList::State
    {
        struct Entry
        {
            detail::RenderGeometry geometry;
            Transform2D transform;
            std::size_t slot{};
            std::size_t offset{};
            bool visible{true};
            bool dirty{};
            bool afterError{};
        };

        // Scene overrides, non-default shaders and blend modes need a schedule. A description
        // follows the scene's structure, while a schedule also depends on the window state.
        struct ViewCache
        {
            struct Plan
            {
                std::optional<detail::ResolvedState> base;
                std::shared_ptr<detail::ViewSchedule> schedule;
            };

            detail::SceneViews::Description description;
            detail::RenderOrdering ordering;
            std::vector<detail::ResolvedState> resolved;
            // Reuse the two most recent submissions for split views and alternate
            // buffers when the previous frame still owns its schedule for replay.
            std::array<Plan, 2> plans;
            std::size_t next{};
            bool described{};

            auto resolve(const detail::SceneViews& source, const detail::ResolvedState& base) -> void;
            auto appendRanges(const RenderList& list, const detail::RenderSnapshot::Layout& layout, detail::ViewSchedule& schedule) const -> void;

            auto invalidate() noexcept -> void
            {
                // Drop obsolete bindings while keeping scratch capacity. Submitted
                // frames still own their schedules until presentation and replay finish.
                resolved.clear();

                if (!described)
                {
                    description.groups.clear();
                    description.ranges.clear();
                    description.candidates.clear();
                }

                for (auto& plan : plans)
                {
                    plan.base.reset();

                    if (plan.schedule.use_count() == 1)
                    {
                        plan.schedule->ranges.clear();
                        plan.schedule->draws.clear();
                    }
                }
            }
        };

        std::shared_ptr<const detail::SceneViews> views;
        std::shared_ptr<ViewCache> viewCache;
        std::vector<Entry> entries;
        detail::RenderSlots slots;
        std::shared_ptr<detail::RenderSnapshot> current;
        EdgeMode edges{EdgeMode::Hard};
        bool inheritsCurveEdges{};
        // Page storage from the last discarded layout. No frame or window refers to this snapshot.
        std::shared_ptr<detail::RenderSnapshot> recycled;
        std::vector<std::size_t> dirty;
        DrawList spare;
        std::vector<Point> spareContour;

        [[nodiscard]] static auto circleDirections(int segments) -> const std::vector<Point>&
        {
            // Segment counts are four times the bounded number of segments per quadrant.
            // Share each table across lists on this thread, including after a list is cleared.
            thread_local std::vector<std::vector<Point>> tables;
            const auto index = static_cast<std::size_t>(segments / 4);

            if (index >= std::size(tables))
            {
                tables.resize(index + 1);
            }

            auto& directions = tables[index];

            if (std::empty(directions))
            {
                // Ellipse closes the contour with the exact starting point.
                const auto sample = Ellipse::directionSampler(segments);
                directions.reserve(static_cast<std::size_t>(segments - 1));

                for (int i = 1; i < segments; ++i)
                {
                    directions.push_back(sample(i));
                }
            }

            return directions;
        }

        auto invalidateLayout() noexcept -> void
        {
            if (viewCache.use_count() > 1)
            {
                viewCache.reset();
            }
            else if (viewCache)
            {
                viewCache->invalidate();
            }

            // A frame still waiting for upload needs its snapshot intact.
            if (current.use_count() == 1)
            {
                // Keep the pages without keeping removed textures alive.
                current->layout.reset();
                recycled = std::move(current);
            }

            current.reset();
            dirty.clear();
        }

        auto markDirty(std::size_t position) -> void
        {
            auto& entry = entries[position];

            if (current && entry.visible && !entry.dirty)
            {
                dirty.push_back(position);
                entry.dirty = true;
            }
        }

        auto recycle(detail::RenderGeometry& geometry) noexcept -> void
        {
            if (auto* list = std::get_if<DrawList>(&geometry.data))
            {
                list->clear();
                spare = std::move(*list);
            }
            else if (auto* fan = std::get_if<detail::RenderGeometry::Fan>(&geometry.data))
            {
                fan->contour.clear();
                spareContour = std::move(fan->contour);
            }
        }

        [[nodiscard]] auto build() -> std::shared_ptr<detail::RenderSnapshot>
        {
            auto result = recycled ? std::exchange(recycled, {}) : std::make_shared<detail::RenderSnapshot>();
            auto layout = std::make_shared<detail::RenderSnapshot::Layout>();
            inheritsCurveEdges = false;
            dirty.clear();
            dirty.reserve(std::size(entries));
            slots.inOrder(
                [&](std::size_t position)
                {
                    auto& entry = entries[position];
                    entry.dirty = false;

                    if (entry.visible)
                    {
                        dirty.push_back(position);
                        // Several empty or failed captures can share one offset.
                        // Remember the order relative to the first geometry error.
                        entry.afterError = !layout->status;
                        entry.offset = layout->count;
                        inheritsCurveEdges |= entry.geometry.inheritsCurveEdges();

                        if (edges == EdgeMode::Smooth)
                        {
                            entry.geometry.prepareSmooth();
                        }

                        layout->append(entry.geometry.selected(edges));
                    }
                });

            auto remaining = layout->count;
            result->layout = std::move(layout);
            result->revision = 1;
            constexpr auto pageSize = detail::RenderSnapshot::PageSize;
            result->pages.resize((remaining + pageSize - 1) / pageSize);

            for (auto& page : result->pages)
            {
                const auto length = std::min(remaining, pageSize);
                remaining -= length;

                // An older snapshot in a waiting frame can still share individual pages.
                if (page.use_count() == 1)
                {
                    page->resize(length);
                }
                else
                {
                    page = std::make_shared<detail::RenderSnapshot::Page>(length);
                }
            }

            result->modified.assign(std::size(result->pages), result->revision);
            return result;
        }

        auto prepareChanges() -> void
        {
            // Only frames still waiting for upload need the old snapshot.
            if (current.use_count() > 1)
            {
                current = std::make_shared<detail::RenderSnapshot>(*current);
            }

            ++current->revision;

            for (const auto position : dirty)
            {
                const auto& entry = entries[position];
                current->prepare(entry.offset, entry.geometry.selected(edges).count());
            }
        }

        // Each position owns a disjoint interval. The caller can partition this
        // span without sharing a cursor, allocating pages or invoking user code.
        auto generate(const detail::RenderSnapshot& result, std::span<const std::size_t> positions) const noexcept -> void
        {
            constexpr auto pageSize = detail::RenderSnapshot::PageSize;

            for (const auto position : positions)
            {
                const auto& entry = entries[position];
                const auto& geometry = entry.geometry.selected(edges);
                const auto count = geometry.count();
                std::size_t first = 0;

                while (first < count)
                {
                    const auto offset = entry.offset + first;
                    const auto pageOffset = offset % pageSize;
                    const auto length = std::min(count - first, pageSize - pageOffset);
                    const auto destination = std::span{*result.pages[offset / pageSize]}.subspan(pageOffset, length);
                    geometry.write(destination, first, entry.transform);
                    first += length;
                }
            }
        }

        [[nodiscard]] auto snapshot(EdgeMode mode) -> std::shared_ptr<const detail::RenderSnapshot>
        {
            if (edges != mode && inheritsCurveEdges)
            {
                invalidateLayout();
            }

            edges = mode;

            if (current && std::empty(dirty))
            {
                return current;
            }

            if (!current || current->revision == std::numeric_limits<std::uint64_t>::max())
            {
                invalidateLayout();
                current = build();
            }
            else
            {
                prepareChanges();
            }

            generate(*current, dirty);

            for (const auto position : dirty)
            {
                entries[position].dirty = false;
            }

            dirty.clear();
            return current;
        }
    };

    auto detail::SceneViews::localBounds(const RenderList& list, RenderId id) noexcept -> Bounds
    {
        const auto position = list.find(id);
        return position == detail::RenderSlots::End ? Bounds{} : list.state_->entries[position].geometry.localBounds();
    }

    auto detail::SceneViews::attach(RenderList& list, std::shared_ptr<const SceneViews> views) noexcept -> void
    {
        if (auto* state = list.state_.get())
        {
            state->views = std::move(views);

            if (!state->views || state->viewCache.use_count() > 1)
            {
                state->viewCache.reset();
            }
            else if (state->viewCache)
            {
                state->viewCache->described = false;
                state->viewCache->invalidate();
            }
        }
    }

    auto detail::SceneViews::update(RenderList& list, std::size_t slot, std::optional<Viewport> viewport, std::optional<Camera> camera,
                                    const std::optional<ShaderBinding>& shader, std::optional<BlendMode> blend) noexcept -> void
    {
        if (!list.state_ || !list.state_->viewCache)
        {
            return;
        }

        // An allocation handler can edit a pose during a cache miss. Detach
        // instead of changing storage still in use by the earlier submission.
        if (list.state_->viewCache.use_count() > 1)
        {
            list.state_->viewCache.reset();
            return;
        }

        // Changing a binding, pose or pane does not require walking every leaf again.
        auto& cache = *list.state_->viewCache;

        if (!cache.described)
        {
            return;
        }

        auto& groups = cache.description.groups;
        const auto group = std::ranges::find(groups, slot, &Group::slot);

        if (group != std::end(groups))
        {
            group->viewport = viewport;
            group->camera = camera;
            group->shader = shader;
            group->blend = blend;
            cache.invalidate();
        }
    }

    RenderList::RenderList() = default;
    RenderList::~RenderList() = default;
    RenderList::RenderList(RenderList&&) noexcept = default;
    auto RenderList::operator=(RenderList&&) noexcept -> RenderList& = default;

    auto RenderList::invalidId() -> std::unexpected<Error>
    {
        return std::unexpected{Error{.code = ErrorCode::InvalidRenderId, .message = "Render ID does not belong to this list"}};
    }

    auto RenderList::find(RenderId id) const noexcept -> std::size_t
    {
        return state_ ? state_->slots.find(id.value_) : detail::RenderSlots::End;
    }

    auto RenderList::capture(const Rectangle& object) -> detail::RenderGeometry
    {
        if (object.outline.visible() || object.rounded() || object.size.width <= 0 || object.size.height <= 0)
        {
            return capture<Rectangle>(object);
        }

        return {.data = detail::RenderGeometry::Quad{.corners = object.corners(0), .color = object.color}};
    }

    auto RenderList::capture(const Circle& object) -> detail::RenderGeometry
    {
        // At subnormal radii a skipped edge can join opposite signed zeros.
        // Preserve both original endpoints in that case.
        if (object.edges == EdgeMode::Smooth || object.outline.visible() || object.radius < std::numeric_limits<float>::min())
        {
            return capture<Circle>(object);
        }

        const Ellipse ellipse{.center = object.center, .radiusX = object.radius, .radiusY = object.radius};
        const auto segments = ellipse.segmentCount();
        detail::RenderGeometry::Fan fan{.center = object.center, .color = object.color, .contour = {}};

        if (segments > 0)
        {
            fan.inheritedRadius = object.edges ? 0 : object.radius;

            if (state_)
            {
                fan.contour = std::exchange(state_->spareContour, {});
            }

            fan.contour.reserve(static_cast<std::size_t>(segments) + 1);
            const auto& directions = State::circleDirections(segments);
            const auto direction = [&directions](int index) { return directions[static_cast<std::size_t>(index - 1)]; };
            ellipse.drawContour<false>(segments, nullptr, direction,
                                       [&](Point from, Point to)
                                       {
                                           if (std::empty(fan.contour))
                                           {
                                               fan.contour.push_back(from);
                                           }

                                           fan.contour.push_back(to);
                                       });
        }

        return {.data = std::move(fan)};
    }

    auto RenderList::append(detail::RenderGeometry geometry) -> RenderId
    {
        if (!state_)
        {
            state_ = std::make_unique<State>();
        }

        const auto position = std::size(state_->entries);
        auto& entry = state_->entries.emplace_back(State::Entry{.geometry = std::move(geometry), .transform = {}});

        try
        {
            const auto [slot, id] = state_->slots.append(position);
            entry.slot = slot;
            state_->invalidateLayout();
            return RenderId{id};
        }
        catch (...)
        {
            state_->entries.pop_back();
            throw;
        }
    }

    auto RenderList::takeCapture() noexcept -> DrawList
    {
        return state_ ? std::exchange(state_->spare, DrawList{}) : DrawList{};
    }

    auto RenderList::replace(RenderId id, detail::RenderGeometry geometry) -> std::expected<void, Error>
    {
        // The callback may have removed the ID, moved the list or relocated this entry.
        const auto position = find(id);

        if (position == detail::RenderSlots::End)
        {
            return invalidId();
        }

        if (auto result = geometry.status(); !result)
        {
            return result;
        }

        const auto edges = state_->edges;

        if (state_->current && state_->entries[position].visible && edges == EdgeMode::Smooth)
        {
            geometry.prepareSmooth();
        }

        auto& entry = state_->entries[position];

        // Replacing a failed capture can fix a layout even when both captures are empty.
        if (state_->current && entry.visible
            && (!state_->current->layout->status || !entry.geometry.selected(edges).sameLayout(geometry.selected(edges))))
        {
            state_->invalidateLayout();
        }
        else
        {
            state_->markDirty(position);
            state_->inheritsCurveEdges |= entry.visible && geometry.inheritsCurveEdges();
        }

        static_assert(std::is_nothrow_move_assignable_v<detail::RenderGeometry>);
        state_->recycle(entry.geometry);
        entry.geometry = std::move(geometry);
        return {};
    }

    auto RenderList::remove(RenderId id) -> std::expected<void, Error>
    {
        const auto position = find(id);

        if (position == detail::RenderSlots::End)
        {
            return invalidId();
        }

        state_->invalidateLayout();
        auto& entries = state_->entries;
        auto& entry = entries[position];
        state_->slots.remove(entry.slot);

        if (position != std::size(entries) - 1)
        {
            entry = std::move(entries.back());
            state_->slots.relocate(entry.slot, position);
        }

        entries.pop_back();
        return {};
    }

    auto RenderList::moveBefore(RenderId id, std::optional<RenderId> before) -> std::expected<void, Error>
    {
        const auto position = find(id);
        const auto target = before ? find(*before) : detail::RenderSlots::End;

        if (position == detail::RenderSlots::End || (before && target == detail::RenderSlots::End))
        {
            return invalidId();
        }

        const auto slot = state_->entries[position].slot;
        const auto next = before ? state_->entries[target].slot : detail::RenderSlots::End;

        if (state_->slots.moveBefore(slot, next))
        {
            state_->invalidateLayout();
        }

        return {};
    }

    auto RenderList::setTransform(RenderId id, Transform2D transform) -> std::expected<void, Error>
    {
        const auto position = find(id);

        if (position == detail::RenderSlots::End)
        {
            return invalidId();
        }

        if (!detail::IsFinite(transform))
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidTransform, .message = "Transform coefficients must be finite"}};
        }

        auto& entry = state_->entries[position];

        if (entry.transform != transform)
        {
            state_->markDirty(position);
            entry.transform = transform;
        }

        return {};
    }

    auto RenderList::setVisible(RenderId id, bool visible) -> std::expected<void, Error>
    {
        const auto position = find(id);

        if (position == detail::RenderSlots::End)
        {
            return invalidId();
        }

        auto& entry = state_->entries[position];

        if (entry.visible != visible)
        {
            state_->invalidateLayout();
            entry.visible = visible;
        }

        return {};
    }

    auto RenderList::contains(RenderId id) const noexcept -> bool
    {
        return find(id) != detail::RenderSlots::End;
    }

    auto RenderList::size() const noexcept -> std::size_t
    {
        return state_ ? std::size(state_->entries) : 0;
    }

    auto RenderList::empty() const noexcept -> bool
    {
        return size() == 0;
    }

    auto RenderList::clear() noexcept -> void
    {
        state_.reset();
    }

    auto RenderList::State::ViewCache::resolve(const detail::SceneViews& source, const detail::ResolvedState& base) -> void
    {
        auto& [groups, ranges, candidates] = description;

        if (!described)
        {
            groups.clear();
            ranges.clear();
            candidates.clear();
            source.describe(description);
            described = true;
        }

        resolved.clear();
        resolved.reserve(std::size(groups) + 1);
        resolved.push_back(base);

        for (const auto& group : groups)
        {
            if (group.parent >= std::size(resolved))
            {
                throw std::logic_error{"Invalid scene view parent"};
            }

            resolved.push_back(detail::ResolveState(
                resolved[group.parent], {.viewport = group.viewport, .camera = group.camera, .shader = group.shader, .blend = group.blend}));
        }
    }

    auto RenderList::State::ViewCache::appendRanges(const RenderList& list, const detail::RenderSnapshot::Layout& layout,
                                                    detail::ViewSchedule& schedule) const -> void
    {
        const auto& ranges = description.ranges;
        schedule.ranges.reserve(std::size(ranges));
        std::span<const detail::MaterialRun> materials{layout.materials};
        const auto limit = std::min(layout.count, layout.errorTriangle);
        const auto boundary = [&](const detail::SceneViews::Range& range) -> const State::Entry&
        {
            const auto position = list.find(range.first);

            if (position == detail::RenderSlots::End || range.group >= std::size(resolved) || !list.state_->entries[position].visible)
            {
                throw std::logic_error{"Invalid scene view boundary"};
            }

            return list.state_->entries[position];
        };

        for (const auto i : std::views::iota(0UZ, std::size(ranges)))
        {
            const auto& range = ranges[i];
            const auto& first = boundary(range);
            const auto& view = resolved[range.group];

            if (first.afterError)
            {
                break;
            }

            if (view.clip && !detail::IsFinite(*view.clip))
            {
                schedule.errorTriangle = first.offset;
                schedule.error = Error{.code = ErrorCode::InvalidClip, .message = "Scene viewport edges and mask must be finite"};
                break;
            }

            if (!detail::IsFinite(view.transform))
            {
                schedule.errorTriangle = first.offset;
                schedule.error = Error{.code = ErrorCode::InvalidTransform, .message = "Scene view must be finite"};
                break;
            }

            const auto end = i + 1 < std::size(ranges) ? boundary(ranges[i + 1]).offset : layout.count;

            if (first.offset > end)
            {
                throw std::logic_error{"Scene views must follow painter order"};
            }

            schedule.append(view, first.offset, std::min(end, limit), materials);

            if (schedule.error)
            {
                break;
            }
        }
    }

    auto RenderList::schedule(const detail::ResolvedState& base) const -> std::shared_ptr<const detail::ViewSchedule>
    {
        if (!state_ || (!state_->views && base.shader.isBuiltin() && base.blend == BlendMode::Alpha && base.edges == EdgeMode::Hard))
        {
            return {};
        }

        if (state_->viewCache)
        {
            for (const auto& plan : state_->viewCache->plans)
            {
                if (plan.base == base)
                {
                    return plan.schedule;
                }
            }
        }

        const auto source = state_->views;
        const auto layout = state_->current->layout;

        // A nested draw needs its own scratch storage while a cache is in use.
        // Allocation can also clear the list or attach its first scene override.
        // Only publish the new cache if it still describes the same inputs.
        const bool reuse = state_->viewCache.use_count() == 1;
        const auto owner = reuse ? state_->viewCache : std::make_shared<State::ViewCache>();

        if (!reuse && state_ && !state_->viewCache && state_->current && state_->current->layout == layout && state_->views == source)
        {
            state_->viewCache = owner;
        }

        auto& cache = *owner;

        if (source)
        {
            cache.resolve(*source, base);
        }

        // Publish the key last. On allocation failure neither an earlier submission
        // nor a retry can see a partially built schedule.
        auto& plan = cache.plans[cache.next];
        plan.base.reset();

        if (plan.schedule.use_count() != 1)
        {
            plan.schedule = std::make_shared<detail::ViewSchedule>();
        }

        auto& schedule = *plan.schedule;
        schedule.ranges.clear();
        schedule.draws.clear();
        schedule.finalOnly = false;
        schedule.error.reset();
        schedule.errorTriangle = std::dynamic_extent;

        if (source)
        {
            cache.appendRanges(*this, *layout, schedule);
        }
        else
        {
            // An ordinary list inherits one binding and blend mode for all of its geometry.
            std::span<const detail::MaterialRun> materials{layout->materials};
            schedule.append(base, 0, std::min(layout->count, layout->errorTriangle), materials);
        }

        // First errors are defined in painter order. Only a valid submission
        // may choose another encoding of those same vertex intervals.
        const auto& candidates = cache.description.candidates;

        if (!schedule.error && layout->status && !std::empty(candidates))
        {
            auto& ordering = cache.ordering;
            ordering.reset();

            for (const auto& candidate : candidates)
            {
                const auto position = find(candidate.leaf);

                if (position == detail::RenderSlots::End || !state_->entries[position].visible)
                {
                    throw std::logic_error{"Invalid scene ordering candidate"};
                }

                const auto& entry = state_->entries[position];
                const auto& geometry = entry.geometry.selected(base.edges);
                ordering.add(entry.offset, geometry.count(), geometry.materials(), candidate.beginsRun);
            }

            ordering.apply(schedule, layout->count, layout->materials);
        }

        plan.base = base;
        cache.next = (cache.next + 1) % std::size(cache.plans);
        return plan.schedule;
    }

    auto RenderList::snapshot(EdgeMode edges) const -> std::shared_ptr<const detail::RenderSnapshot>
    {
        return state_ ? state_->snapshot(edges) : nullptr;
    }
}
