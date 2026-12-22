module fungl;

import std;
import :render_slots;
import :render_snapshot;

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
        };

        std::vector<Entry> entries;
        detail::RenderSlots slots;
        std::shared_ptr<detail::RenderSnapshot> current;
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
                        entry.offset = layout->count;
                        layout->append(entry.geometry);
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
                current->prepare(entry.offset, entry.geometry.count());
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
                const auto count = entry.geometry.count();
                std::size_t first = 0;

                while (first < count)
                {
                    const auto offset = entry.offset + first;
                    const auto pageOffset = offset % pageSize;
                    const auto length = std::min(count - first, pageSize - pageOffset);
                    const auto destination = std::span{*result.pages[offset / pageSize]}.subspan(pageOffset, length);
                    entry.geometry.write(destination, first, entry.transform);
                    first += length;
                }
            }
        }

        [[nodiscard]] auto snapshot() -> std::shared_ptr<const detail::RenderSnapshot>
        {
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
        if (object.outline.visible() || object.radius < std::numeric_limits<float>::min())
        {
            return capture<Circle>(object);
        }

        const Ellipse ellipse{.center = object.center, .radiusX = object.radius, .radiusY = object.radius};
        const auto segments = ellipse.segmentCount();
        detail::RenderGeometry::Fan fan{.center = object.center, .color = object.color, .contour = {}};

        if (segments > 0)
        {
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

        auto& entry = state_->entries[position];

        // Replacing a failed capture can fix a layout even when both captures are empty.
        if (state_->current && entry.visible && (!state_->current->layout->status || !entry.geometry.sameLayout(geometry)))
        {
            state_->invalidateLayout();
        }
        else
        {
            state_->markDirty(position);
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

        if (!std::isfinite(transform.xx) || !std::isfinite(transform.xy) || !std::isfinite(transform.yx) || !std::isfinite(transform.yy)
            || !std::isfinite(transform.tx) || !std::isfinite(transform.ty))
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

    auto RenderList::snapshot() const -> std::shared_ptr<const detail::RenderSnapshot>
    {
        return state_ ? state_->snapshot() : nullptr;
    }
}
