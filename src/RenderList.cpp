module fungl;

import std;
import :render_snapshot;

namespace fungl
{
    struct RenderList::State
    {
        struct Entry
        {
            DrawList geometry;
            Transform2D transform;
            std::size_t offset{};
            bool visible{true};
            bool dirty{};
        };

        std::list<Entry> entries;
        std::unordered_map<std::uint64_t, std::list<Entry>::iterator> index;
        std::shared_ptr<const detail::RenderSnapshot> current;
        std::vector<Entry*> dirty;

        auto invalidateLayout() noexcept -> void
        {
            current.reset();
            dirty.clear();
        }

        auto markDirty(Entry& entry) -> void
        {
            if (current && entry.visible && !entry.dirty)
            {
                dirty.push_back(&entry);
                entry.dirty = true;
            }
        }

        // Flatten positions only. Color and texel coordinates belong to the capture.
        static auto write(detail::RenderSnapshot& result, const Entry& entry) -> void
        {
            constexpr auto pageSize = detail::RenderSnapshot::PageSize;
            const auto& matrix = entry.transform;
            auto remaining = entry.geometry.triangles();
            auto offset = entry.offset;

            while (!std::empty(remaining))
            {
                auto& page = result.pages[offset / pageSize];

                if (page.use_count() > 1)
                {
                    page = std::make_shared<detail::RenderSnapshot::Page>(*page);
                }

                const auto length = std::min(std::size(remaining), pageSize - offset % pageSize);
                const auto destination = std::span{*page}.subspan(offset % pageSize, length);
                std::ranges::copy(remaining.first(length), std::begin(destination));

                if (matrix != Transform2D{})
                {
                    for (auto& triangle : destination)
                    {
                        for (auto& vertex : triangle)
                        {
                            const auto x = vertex.x;
                            const auto y = vertex.y;
                            vertex.x = matrix.xx * x + matrix.xy * y + matrix.tx;
                            vertex.y = matrix.yx * x + matrix.yy * y + matrix.ty;
                        }
                    }
                }

                remaining = remaining.subspan(length);
                offset += length;
            }
        }

        [[nodiscard]] auto build() -> std::shared_ptr<const detail::RenderSnapshot>
        {
            auto result = std::make_shared<detail::RenderSnapshot>();
            auto textures = std::make_shared<std::vector<detail::TextureRun>>();

            for (auto& entry : entries)
            {
                entry.dirty = false;

                if (!entry.visible)
                {
                    continue;
                }

                entry.offset = result->count;
                result->count += std::size(entry.geometry.triangles());

                for (auto run : detail::TextureRuns(entry.geometry))
                {
                    run.firstTriangle += entry.offset;

                    if (!std::empty(*textures))
                    {
                        auto& last = textures->back();

                        if (last.firstTriangle + last.triangleCount == run.firstTriangle && last.source == run.source)
                        {
                            last.triangleCount += run.triangleCount;
                            continue;
                        }
                    }

                    textures->push_back(std::move(run));
                }
            }

            result->textures = std::move(textures);
            constexpr auto pageSize = detail::RenderSnapshot::PageSize;

            for (std::size_t first = 0; first < result->count; first += pageSize)
            {
                result->pages.push_back(std::make_shared<detail::RenderSnapshot::Page>(std::min(result->count - first, pageSize)));
            }

            for (const auto& entry : entries)
            {
                if (entry.visible)
                {
                    write(*result, entry);
                }
            }

            return result;
        }

        [[nodiscard]] auto snapshot() -> std::shared_ptr<const detail::RenderSnapshot>
        {
            if (!current)
            {
                current = build();
            }
            else if (!std::empty(dirty))
            {
                // The previous revision can still be pending in this window or another one.
                auto next = std::make_shared<detail::RenderSnapshot>(*current);

                for (const auto* entry : dirty)
                {
                    write(*next, *entry);
                }

                for (auto* entry : dirty)
                {
                    entry->dirty = false;
                }

                dirty.clear();
                current = std::move(next);
            }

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

    auto RenderList::append(DrawList capture) -> RenderId
    {
        if (!state_)
        {
            state_ = std::make_unique<State>();
        }

        // Never recycle a slot's ID, including across moves, clears and unrelated lists.
        static std::atomic<std::uint64_t> next{1};
        const RenderId id{next.fetch_add(1, std::memory_order_relaxed)};
        std::list<State::Entry> added;
        added.push_back({.geometry = std::move(capture), .transform = {}});
        state_->index.emplace(id.value_, std::begin(added));
        state_->entries.splice(std::end(state_->entries), added);
        state_->invalidateLayout();
        return id;
    }

    auto RenderList::replace(RenderId id, DrawList capture) -> std::expected<void, Error>
    {
        if (!contains(id))
        {
            return invalidId();
        }

        auto& entry = *state_->index.at(id.value_);

        if (entry.visible)
        {
            const auto sameRun = [](const detail::TextureRun& left, const detail::TextureRun& right)
            { return left.firstTriangle == right.firstTriangle && left.triangleCount == right.triangleCount && left.source == right.source; };

            if (std::size(entry.geometry.triangles()) != std::size(capture.triangles())
                || !std::ranges::equal(detail::TextureRuns(entry.geometry), detail::TextureRuns(capture), sameRun))
            {
                state_->invalidateLayout();
            }
            else
            {
                state_->markDirty(entry);
            }
        }

        entry.geometry = std::move(capture);
        return {};
    }

    auto RenderList::remove(RenderId id) -> std::expected<void, Error>
    {
        if (!contains(id))
        {
            return invalidId();
        }

        state_->invalidateLayout();
        state_->entries.erase(state_->index.at(id.value_));
        state_->index.erase(id.value_);
        return {};
    }

    auto RenderList::moveBefore(RenderId id, std::optional<RenderId> before) -> std::expected<void, Error>
    {
        if (!contains(id) || (before && !contains(*before)))
        {
            return invalidId();
        }

        auto& entries = state_->entries;
        const auto position = before ? state_->index.at(before->value_) : std::end(entries);
        const auto item = state_->index.at(id.value_);

        if (position != item && position != std::next(item))
        {
            entries.splice(position, entries, item);
            state_->invalidateLayout();
        }

        return {};
    }

    auto RenderList::setTransform(RenderId id, Transform2D transform) -> std::expected<void, Error>
    {
        if (!contains(id))
        {
            return invalidId();
        }

        if (!std::isfinite(transform.xx) || !std::isfinite(transform.xy) || !std::isfinite(transform.yx) || !std::isfinite(transform.yy)
            || !std::isfinite(transform.tx) || !std::isfinite(transform.ty))
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidTransform, .message = "Transform coefficients must be finite"}};
        }

        auto& entry = *state_->index.at(id.value_);

        if (entry.transform != transform)
        {
            state_->markDirty(entry);
            entry.transform = transform;
        }

        return {};
    }

    auto RenderList::setVisible(RenderId id, bool visible) -> std::expected<void, Error>
    {
        if (!contains(id))
        {
            return invalidId();
        }

        auto& entry = *state_->index.at(id.value_);

        if (entry.visible != visible)
        {
            state_->invalidateLayout();
            entry.visible = visible;
        }

        return {};
    }

    auto RenderList::contains(RenderId id) const noexcept -> bool
    {
        return state_ && state_->index.contains(id.value_);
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
