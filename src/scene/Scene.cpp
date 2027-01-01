module fungl.scene;

import std;
import fungl;

namespace fungl::scene
{
    namespace
    {
        // A slot can be reused after removal, clear or a move into another scene.
        // Never wrap the issuer, even after a failed allocation.
        [[nodiscard]] auto NextGeneration() -> std::uint64_t
        {
            static std::atomic<std::uint64_t> next{1};
            auto generation = next.load(std::memory_order_relaxed);

            while (generation != std::numeric_limits<std::uint64_t>::max())
            {
                if (next.compare_exchange_weak(generation, generation + 1, std::memory_order_relaxed))
                {
                    return generation;
                }
            }

            throw std::length_error{"Scene node ID space exhausted"};
        }

        [[nodiscard]] auto InvalidNode(std::string_view operation) -> std::unexpected<Error>
        {
            return std::unexpected{
                Error{.code = ErrorCode::InvalidNodeId, .message = std::format("Scene::{} requires a live node ID from this scene", operation)}};
        }

        [[nodiscard]] auto InvalidOperation(std::string_view operation, std::string_view reason) -> std::unexpected<Error>
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = std::format("Scene::{} {}", operation, reason)}};
        }

        [[nodiscard]] auto Finite(const Transform2D& matrix) noexcept -> bool
        {
            return std::isfinite(matrix.xx) && std::isfinite(matrix.xy) && std::isfinite(matrix.yx) && std::isfinite(matrix.yy)
                   && std::isfinite(matrix.tx) && std::isfinite(matrix.ty);
        }

        auto Include(Bounds& result, Bounds box) noexcept -> void
        {
            if (box.empty())
            {
                return;
            }

            if (result.empty())
            {
                result = box;
                return;
            }

            result.left = std::min(result.left, box.left);
            result.top = std::min(result.top, box.top);
            result.right = std::max(result.right, box.right);
            result.bottom = std::max(result.bottom, box.bottom);
        }

        [[nodiscard]] auto Outside(Point low, Point high, const Transform2D& inverse, Bounds box) -> bool
        {
            // Use the same inverse as the exact test. Projecting a leaf's box forward can
            // miss an edge after rounding or cancellation. Each coordinate of the inverse
            // is monotone in each input, so its two extrema lie at these corners.
            const Point xMin{.x = inverse.xx < 0 ? high.x : low.x, .y = inverse.xy < 0 ? high.y : low.y};
            const Point xMax{.x = inverse.xx < 0 ? low.x : high.x, .y = inverse.xy < 0 ? low.y : high.y};
            const Point yMin{.x = inverse.yx < 0 ? high.x : low.x, .y = inverse.yy < 0 ? high.y : low.y};
            const Point yMax{.x = inverse.yx < 0 ? low.x : high.x, .y = inverse.yy < 0 ? low.y : high.y};
            return inverse.apply(xMin).x >= box.right || inverse.apply(xMax).x < box.left || inverse.apply(yMin).y >= box.bottom
                   || inverse.apply(yMax).y < box.top;
        }

        // During commit the scene owns every entry, all matrices are validated
        // and there are no callbacks. A rejected list edit is an internal bug.
        auto CheckEntry(const std::expected<void, Error>& result) noexcept -> void
        {
            if (!result)
            {
                std::terminate();
            }
        }
    }

    struct Scene::State final : detail::SceneViews
    {
        static constexpr auto Root = 0UZ;
        static constexpr auto End = std::numeric_limits<std::size_t>::max();

        struct Node
        {
            std::uint64_t generation{};
            std::size_t parent{End};
            std::size_t viewParent{End};
            std::size_t first{End};
            std::size_t last{End};
            std::size_t previous{End};
            std::size_t next{End}; // Next free slot while vacant.
            std::optional<RenderId> entry;
            mutable std::optional<Bounds> cachedBounds;
            Transform2D local;
            Transform2D world;
            bool visible{true};
            bool effective{true};
            RenderOrder renderOrder{RenderOrder::Painter};
            std::optional<Viewport> viewport;
            std::optional<Camera> camera;
            std::optional<ShaderBinding> shader;
            std::optional<BlendMode> blend;

            [[nodiscard]] auto hasView() const noexcept -> bool
            {
                return viewport || camera || shader || blend;
            }
        };

        struct Change
        {
            std::size_t index;
            Transform2D world;
            bool effective;
        };

        // One run of leaves in the same view, in front-to-back order. Each cell
        // stores one bit per leaf, even for large or densely overlapping objects.
        struct PickGrid
        {
            static constexpr auto Coarse = 4UZ;
            static constexpr auto Side = Coarse * Coarse;
            static constexpr auto Bits = std::numeric_limits<std::uint64_t>::digits;
            using Edges = std::array<float, Side + 1>;
            using Block = std::array<std::uint64_t, Side * Side>;

            ViewMapping mapping;
            Edges x{};
            Edges y{};
            std::vector<std::size_t> leaves;
            std::vector<Block> blocks;

            explicit PickGrid(ViewMapping view) : mapping{std::move(view)}
            {
            }

            // These edges only choose the search region. A point outside the estimated
            // extent always falls back to the ordinary walk.
            [[nodiscard]] auto initialize(Size size) -> bool
            {
                const auto inverse = mapping.windowTransform(size).inverse();

                if (!inverse)
                {
                    return false;
                }

                const auto width = static_cast<float>(size.width);
                const auto height = static_cast<float>(size.height);
                const std::array corners{inverse->apply({}), inverse->apply({.x = width}), inverse->apply({.y = height}),
                                         inverse->apply({.x = width, .y = height})};

                if (!std::ranges::all_of(corners, [](Point p) { return std::isfinite(p.x) && std::isfinite(p.y); }))
                {
                    return false;
                }

                const auto [left, right] = std::ranges::minmax(corners, {}, &Point::x);
                const auto [top, bottom] = std::ranges::minmax(corners, {}, &Point::y);

                for (auto i : std::views::iota(0UZ, Side + 1))
                {
                    const auto t = static_cast<float>(i) / static_cast<float>(Side);
                    x[i] = std::lerp(left.x, right.x, t);
                    y[i] = std::lerp(top.y, bottom.y, t);
                }

                return x.front() < x.back() && y.front() < y.back();
            }

            auto add(std::size_t index, const Transform2D& inverse, Bounds box) -> void
            {
                const auto bit = std::size(leaves) % Bits;

                if (bit == 0)
                {
                    blocks.emplace_back();
                }

                leaves.push_back(index);
                const auto mask = std::uint64_t{1} << bit;
                const auto overlaps = [&](std::size_t column, std::size_t row, std::size_t span)
                { return !Outside({.x = x[column], .y = y[row]}, {.x = x[column + span], .y = y[row + span]}, inverse, box); };

                // First reject whole 4x4 regions, then test only their constituent cells.
                for (auto region : std::views::iota(0UZ, Side))
                {
                    const auto left = (region % Coarse) * Coarse;
                    const auto top = (region / Coarse) * Coarse;

                    if (!overlaps(left, top, Coarse))
                    {
                        continue;
                    }

                    for (auto cell : std::views::iota(0UZ, Side))
                    {
                        const auto col = left + (cell % Coarse);
                        const auto row = top + (cell / Coarse);

                        if (overlaps(col, row, 1))
                        {
                            blocks.back()[(row * Side) + col] |= mask;
                        }
                    }
                }
            }

            [[nodiscard]] auto visit(Point point, const auto& test) const -> bool
            {
                if (point.x < x.front() || point.x >= x.back() || point.y < y.front() || point.y >= y.back())
                {
                    return false;
                }

                const auto col = static_cast<std::size_t>(std::ranges::upper_bound(x, point.x) - std::begin(x) - 1);
                const auto row = static_cast<std::size_t>(std::ranges::upper_bound(y, point.y) - std::begin(y) - 1);
                const auto cell = (row * Side) + col;

                for (auto&& [start, block] : std::views::zip(std::views::iota(0UZ), blocks))
                {
                    auto bits = block[cell];

                    while (bits != 0)
                    {
                        test(leaves[(start * Bits) + static_cast<std::size_t>(std::countr_zero(bits))], mapping);
                        bits &= bits - 1;
                    }
                }

                return true;
            }
        };

        struct PickIndex
        {
            static constexpr auto InitialDelay = 8UZ;
            std::uint64_t revision;
            Size windowSize;
            ViewMapping view;
            std::vector<PickGrid> grids;
            std::size_t delay;
            std::size_t queries{};

            [[nodiscard]] auto nextDelay() const noexcept -> std::size_t
            {
                // Keep waiting through edits that arrive before a build. If an index
                // survived only a few lookups, back off until the scene settles.
                if (queries <= delay)
                {
                    return delay;
                }

                constexpr auto maxDelay = 16 * InitialDelay;
                return queries - delay < 2 * InitialDelay ? std::min(2 * delay, maxDelay) : InitialDelay;
            }
        };

        mutable std::optional<PickIndex> pickIndex;
        std::vector<Node> nodes;
        std::vector<Change> changes;
        std::vector<std::size_t> pending; // Slot to final edit in the current batch.
        std::size_t free{End};
        std::size_t count{};
        std::size_t viewCount{};
        std::size_t optimizedCount{};
        std::uint64_t membershipRevision{};
        std::uint64_t pickRevision{};

        State() : nodes(1)
        {
            nodes[Root].generation = NextGeneration();
        }

        [[nodiscard]] auto needsDescription() const noexcept -> bool
        {
            return viewCount != 0 || optimizedCount != 0;
        }

        static auto publish(RenderList& list, const std::shared_ptr<State>& state) noexcept -> void
        {
            attach(list, state->needsDescription() ? state : nullptr);
        }

        [[nodiscard]] auto childView(std::size_t parent) const noexcept -> std::size_t
        {
            const auto& node = nodes[parent];
            return node.viewport || node.camera ? parent : node.viewParent;
        }

        // Only a reparent or the creation/removal of a view boundary changes
        // these links. Nested boundaries still own their entire subtrees.
        auto refreshViews(std::size_t root) noexcept -> void
        {
            auto current = nodes[root].first;

            while (current != End)
            {
                auto& node = nodes[current];
                node.viewParent = childView(node.parent);

                if (!node.viewport && !node.camera && node.first != End)
                {
                    current = node.first;
                    continue;
                }

                while (current != root && nodes[current].next == End)
                {
                    current = nodes[current].parent;
                }

                current = current == root ? End : nodes[current].next;
            }
        }

        static auto setView(RenderList& list, const std::shared_ptr<State>& state, std::size_t slot, std::optional<Viewport> viewport,
                            std::optional<Camera> camera, std::optional<ShaderBinding> shader, std::optional<BlendMode> blend) noexcept -> void
        {
            auto& node = state->nodes[slot];
            const bool hadView = node.hasView();
            const bool boundary = node.viewport || node.camera;

            if (node.viewport != viewport || node.camera != camera)
            {
                ++state->pickRevision;
            }

            node.viewport = viewport;
            node.camera = camera;
            node.shader = std::move(shader);
            node.blend = blend;

            if (boundary != (node.viewport || node.camera))
            {
                state->refreshViews(slot);
            }

            // Replacing an existing override leaves all range boundaries intact.
            if (hadView && node.hasView())
            {
                SceneViews::update(list, slot, viewport, camera, node.shader, blend);
                return;
            }

            if (node.hasView())
            {
                ++state->viewCount;
            }
            else if (hadView)
            {
                --state->viewCount;
            }

            publish(list, state);
        }

    private:
        auto describeLeaf(Description& result, const Node& node, std::size_t group) const -> void
        {
            if (!node.entry)
            {
                return;
            }

            if (std::empty(result.ranges) || result.ranges.back().group != group)
            {
                result.ranges.push_back({.first = *node.entry, .group = group});
            }

            if (optimizedCount != 0 && nodes[node.parent].renderOrder == RenderOrder::Optimized)
            {
                // Check the actual sibling link. Even an empty or hidden subgroup
                // separates runs, as does a hidden leaf between visible siblings.
                const auto previous = node.previous;
                const bool begins = previous == End || !nodes[previous].entry || !nodes[previous].effective;
                result.candidates.push_back({.leaf = *node.entry, .beginsRun = begins});
            }
        }

        // Build the visible painter-order ranges only when the list requests them.
        // Parent links in the description double as the stack of entered views.
        auto describe(Description& result) const -> void override
        {
            auto current = Root;
            std::size_t group{};

            for (;;)
            {
                const auto& node = nodes[current];

                if (node.effective)
                {
                    if (node.hasView())
                    {
                        // A leaf shader or blend mode enters and leaves its own scope around this entry alone.
                        result.groups.push_back({.parent = group,
                                                 .viewport = node.viewport,
                                                 .camera = node.camera,
                                                 .shader = node.shader,
                                                 .blend = node.blend,
                                                 .slot = current});
                        group = std::size(result.groups);
                    }

                    describeLeaf(result, node, group);

                    if (node.first != End)
                    {
                        current = node.first;
                        continue;
                    }
                }

                // Leave this subtree and every completed ancestor before entering a sibling.
                for (;;)
                {
                    const auto& done = nodes[current];

                    if (group != 0 && result.groups[group - 1].slot == current)
                    {
                        group = result.groups[group - 1].parent;
                    }

                    if (done.next != End)
                    {
                        current = done.next;
                        break;
                    }

                    if (done.parent == End)
                    {
                        return;
                    }

                    current = done.parent;
                }
            }
        }

    public:
        [[nodiscard]] auto id(std::size_t index) const noexcept -> NodeId
        {
            NodeId result;
            result.slot_ = index;
            result.generation_ = nodes[index].generation;
            return result;
        }

        [[nodiscard]] auto linkId(std::size_t index) const noexcept -> std::optional<NodeId>
        {
            if (index == End)
            {
                return std::nullopt;
            }

            return id(index);
        }

        // Only leaves have geometry. A successful capture replacement clears
        // the box, and removing a leaf resets its entire slot before reuse.
        [[nodiscard]] auto leafBounds(const RenderList& list, std::size_t index, RenderId entry) const noexcept -> Bounds
        {
            const auto& node = nodes[index];

            if (!node.cachedBounds)
            {
                node.cachedBounds = localBounds(list, entry);
            }

            return *node.cachedBounds;
        }

        // Node::world already includes every model transform up to the nearest viewport.
        // Only camera and viewport overrides need to be replayed for a query.
        [[nodiscard]] auto parentView(std::size_t index, ViewMapping view) const -> ViewMapping
        {
            const auto nearest = nodes[index].viewParent;

            if (nearest == End)
            {
                return view;
            }

            std::vector<std::size_t> ancestors;

            for (auto parent = nodes[nearest].viewParent; parent != End; parent = nodes[parent].viewParent)
            {
                ancestors.push_back(parent);
            }

            for (const auto parent : ancestors | std::views::reverse)
            {
                view = view.nested({.viewport = nodes[parent].viewport, .camera = nodes[parent].camera});
            }

            return view.nested({.viewport = nodes[nearest].viewport, .camera = nodes[nearest].camera});
        }

        // Walk backwards in painter order without recursion, saving a view only at a boundary.
        auto visitLeaves(std::size_t start, ViewMapping view, const auto& visit) const -> void
        {
            std::vector<std::pair<std::size_t, ViewMapping>> parents;
            auto current = start;

            for (;;)
            {
                const auto& node = nodes[current];

                if (node.effective && node.last != End)
                {
                    if (node.viewport || node.camera)
                    {
                        parents.emplace_back(current, view);
                        view = view.nested({.viewport = node.viewport, .camera = node.camera});
                    }

                    current = node.last;
                    continue;
                }

                if (node.effective && node.entry && visit(current, *node.entry, view))
                {
                    return;
                }

                while (current != start && nodes[current].previous == End)
                {
                    current = nodes[current].parent;

                    if (!std::empty(parents) && parents.back().first == current)
                    {
                        view = parents.back().second;
                        parents.pop_back();
                    }
                }

                if (current == start)
                {
                    return;
                }

                current = nodes[current].previous;
            }
        }

        [[nodiscard]] auto buildIndex(const RenderList& items, PickIndex& cache) const -> bool
        {
            std::vector<PickGrid> grids;
            std::optional<std::size_t> boundary;
            bool complete = true;
            const auto add = [&](std::size_t index, RenderId entry, const ViewMapping& mapping)
            {
                const auto& node = nodes[index];
                const auto inverse = node.world.inverse();

                if (!inverse)
                {
                    return false;
                }

                const auto box = leafBounds(items, index, entry);

                if (box.empty())
                {
                    return false;
                }

                if (boundary != node.viewParent)
                {
                    // Avoid allocating a separate grid for every leaf in highly fragmented scenes.
                    if (std::size(grids) > count / PickGrid::Bits || !grids.emplace_back(mapping).initialize(cache.windowSize))
                    {
                        complete = false;
                        return true;
                    }

                    boundary = node.viewParent;
                }

                grids.back().add(index, *inverse, box);
                return false;
            };
            visitLeaves(Root, cache.view, add);

            if (complete)
            {
                cache.grids = std::move(grids);
            }

            return complete;
        }

        // Do not rebuild an index every frame for an animated scene. Repeated filtered
        // queries without intervening geometry edits amortize the initial traversal.
        [[nodiscard]] auto useIndex(const RenderList& list, Point position, Size size, const ViewMapping& view, const auto& test) const -> bool
        {
            if (count < PickGrid::Bits)
            {
                return false;
            }

            if (!pickIndex || pickIndex->revision != pickRevision || pickIndex->windowSize != size || pickIndex->view != view)
            {
                const auto delay = pickIndex ? pickIndex->nextDelay() : PickIndex::InitialDelay;
                pickIndex.emplace(PickIndex{.revision = pickRevision, .windowSize = size, .view = view, .grids = {}, .delay = delay});
            }

            auto& cache = *pickIndex;

            ++cache.queries;

            if (cache.queries <= cache.delay)
            {
                return false;
            }

            if (cache.queries == cache.delay + 1)
            {
                try
                {
                    if (!buildIndex(list, cache))
                    {
                        return false;
                    }
                }
                catch (const std::bad_alloc&)
                {
                    // The spatial index is optional. No predicate has run and no partial index was published.
                    return false;
                }
            }

            if (std::empty(cache.grids))
            {
                return false;
            }

            return std::ranges::all_of(cache.grids,
                                       [&](const PickGrid& grid)
                                       {
                                           const auto point = grid.mapping.toLocal(position, size);
                                           return !point || grid.visit(*point, test);
                                       });
        }

        auto link(std::size_t index, std::size_t parent, std::size_t before) noexcept -> void
        {
            auto& node = nodes[index];
            auto& previous = before == End ? nodes[parent].last : nodes[before].previous;
            node.parent = parent;
            node.viewParent = childView(parent);
            node.previous = previous;
            node.next = before;
            (previous == End ? nodes[parent].first : nodes[previous].next) = index;
            previous = index;
        }

        auto unlink(std::size_t index) noexcept -> void
        {
            auto& node = nodes[index];
            auto& parent = nodes[node.parent];
            (node.previous == End ? parent.first : nodes[node.previous].next) = node.next;
            (node.next == End ? parent.last : nodes[node.next].previous) = node.previous;
            node.parent = End;
            node.previous = End;
            node.next = End;
        }

        [[nodiscard]] auto append(std::size_t parent, std::optional<RenderId> entry) -> NodeId
        {
            const auto generation = NextGeneration();

            if (free == End)
            {
                nodes.emplace_back();
                free = std::size(nodes) - 1;
            }

            const auto index = free;
            auto& node = nodes[index];
            free = node.next;
            node.generation = generation;
            node.entry = entry;
            node.world = nodes[parent].world;
            node.effective = nodes[parent].effective;
            link(index, parent, End);
            ++count;
            ++membershipRevision;
            ++pickRevision;
            return id(index);
        }

        // The next sibling of this node or of the first ancestor that has one.
        [[nodiscard]] auto afterSubtree(std::size_t index) const noexcept -> std::size_t
        {
            while (index != End && nodes[index].next == End)
            {
                index = nodes[index].parent;
            }

            return index == End ? End : nodes[index].next;
        }

        [[nodiscard]] auto nextEntry(std::size_t index) const noexcept -> std::optional<RenderId>
        {
            auto current = afterSubtree(index);

            while (current != End && !nodes[current].entry)
            {
                const auto first = nodes[current].first;
                current = first != End ? first : afterSubtree(current);
            }

            return current == End ? std::nullopt : nodes[current].entry;
        }

        // The tree already has its new order. Walk the moved interval backwards
        // so each leaf becomes the next insertion point, even across empty groups.
        auto orderSubtree(RenderList& list, std::size_t index) const -> void
        {
            auto before = nextEntry(index);
            auto current = index;

            for (;;)
            {
                while (nodes[current].last != End)
                {
                    current = nodes[current].last;
                }

                if (const auto entry = nodes[current].entry)
                {
                    CheckEntry(list.moveBefore(*entry, before));
                    before = entry;
                }

                while (current != index && nodes[current].previous == End)
                {
                    current = nodes[current].parent;
                }

                if (current == index)
                {
                    return;
                }

                current = nodes[current].previous;
            }
        }

        [[nodiscard]] auto stageRoot(std::size_t index, std::size_t parent, const Transform2D& local, bool visible, bool startsViewport) -> bool
        {
            const auto world = parent == End || startsViewport ? local : nodes[parent].world * local;

            if (!Finite(world))
            {
                return false;
            }

            changes.push_back({.index = index, .world = world, .effective = visible && (parent == End || nodes[parent].effective)});
            return true;
        }

        // The scratch array starts with disjoint roots and doubles as a parent-first
        // work queue. Copy each parent before growing it, even for very deep trees.
        [[nodiscard]] auto stageDescendants(const auto& local) -> bool
        {
            std::size_t next{};

            while (next < std::size(changes))
            {
                const auto change = changes[next++];

                for (auto child = nodes[change.index].first; child != End; child = nodes[child].next)
                {
                    const auto& node = nodes[child];
                    const auto& transform = local(child);
                    const auto composed = node.viewport ? transform : change.world * transform;

                    if (!Finite(composed))
                    {
                        return false;
                    }

                    changes.push_back({.index = child, .world = composed, .effective = change.effective && node.visible});
                }
            }

            return true;
        }

        [[nodiscard]] auto stage(std::size_t index, std::size_t parent, const Transform2D& local, bool visible, bool startsViewport) -> bool
        {
            changes.clear();
            return stageRoot(index, parent, local, visible, startsViewport)
                   && stageDescendants([this](std::size_t child) -> const Transform2D& { return nodes[child].local; });
        }

        [[nodiscard]] auto hasEditedAncestor(std::size_t index) const noexcept -> bool
        {
            for (auto parent = nodes[index].parent; parent != End; parent = nodes[parent].parent)
            {
                if (pending[parent] != End)
                {
                    return true;
                }
            }

            return false;
        }

        [[nodiscard]] auto stageBatch(std::span<const TransformEdit> edits) -> bool
        {
            changes.clear();

            // Resolve the final pose, independent of the order of parent and child edits.
            for (auto&& [i, edit] : std::views::zip(std::views::iota(0UZ), edits))
            {
                const auto index = edit.id.slot_;

                if (pending[index] != i || hasEditedAncestor(index))
                {
                    continue;
                }

                const auto& node = nodes[index];

                if (!stageRoot(index, node.parent, edit.local, node.visible, node.viewport.has_value()))
                {
                    return false;
                }
            }

            return stageDescendants([&](std::size_t child) -> const Transform2D&
                                    { return pending[child] == End ? nodes[child].local : edits[pending[child]].local; });
        }

        [[nodiscard]] auto edit(RenderList& list, std::string_view operation, std::size_t index, std::size_t parent, Transform2D local, bool visible)
            -> std::expected<void, Error>
        {
            auto& node = nodes[index];

            if (node.parent == parent && node.local == local && node.visible == visible)
            {
                return {};
            }

            if (!Finite(local) || !stage(index, parent, local, visible, node.viewport.has_value()))
            {
                return std::unexpected{Error{.code = ErrorCode::InvalidTransform,
                                             .message = std::format("Scene::{} requires finite local and world transforms", operation)}};
            }

            if (node.parent != parent)
            {
                unlink(index);
                link(index, parent, End);
                refreshViews(index);
                ++membershipRevision;
                orderSubtree(list, index);
            }

            // Keep local edits even when a singular or hidden parent masks them.
            node.local = local;
            node.visible = visible;
            commit(list);
            return {};
        }

        auto commit(RenderList& list) noexcept -> void
        {
            if (!std::empty(changes))
            {
                ++pickRevision;
            }

            for (const auto& change : changes)
            {
                auto& target = nodes[change.index];

                if (target.entry && target.world != change.world)
                {
                    CheckEntry(list.setTransform(*target.entry, change.world));
                }

                if (target.entry && target.effective != change.effective)
                {
                    CheckEntry(list.setVisible(*target.entry, change.effective));
                }

                target.world = change.world;
                target.effective = change.effective;
            }
        }

        // Detach once, then prune the first remaining branch bottom-up. The
        // detached node's missing parent marks the end of this traversal.
        auto remove(RenderList& list, std::size_t index) -> void
        {
            ++membershipRevision;
            ++pickRevision;
            unlink(index);

            while (index != End)
            {
                auto& node = nodes[index];

                if (node.first != End)
                {
                    index = node.first;
                    continue;
                }

                const auto parent = node.parent;

                if (parent != End)
                {
                    unlink(index);
                }

                if (node.entry)
                {
                    CheckEntry(list.remove(*node.entry));
                }

                if (node.hasView())
                {
                    --viewCount;
                }

                if (node.renderOrder == RenderOrder::Optimized)
                {
                    --optimizedCount;
                }

                node = {};
                node.next = free;
                free = index;
                --count;
                index = parent;
            }
        }
    };

    Scene::Scene() = default;
    Scene::~Scene() = default;
    Scene::Scene(Scene&&) noexcept = default;
    auto Scene::operator=(Scene&&) noexcept -> Scene& = default;

    auto Scene::root() const -> NodeId
    {
        // A moved-from scene issues its own new root only when needed.
        if (!state_)
        {
            state_ = std::make_shared<State>();
        }

        return state_->id(State::Root);
    }

    auto Scene::checkGroup(NodeId group, std::string_view operation) const -> std::expected<void, Error>
    {
        if (!contains(group))
        {
            return InvalidNode(operation);
        }

        if (state_->nodes[group.slot_].entry)
        {
            return InvalidOperation(operation, "requires a group");
        }

        return {};
    }

    auto Scene::addGroup(NodeId parent) -> std::expected<NodeId, Error>
    {
        if (auto valid = checkGroup(parent, "addGroup"); !valid)
        {
            return std::unexpected{std::move(valid.error())};
        }

        return state_->append(parent.slot_, std::nullopt);
    }

    auto Scene::append(NodeId parent, RenderId entry) -> std::expected<NodeId, Error>
    {
        // Capture already appended the entry. Roll back only this addition if
        // the parent disappeared or allocating the node fails.
        struct Pending
        {
            Pending(RenderList& owner, RenderId id) noexcept : list{owner}, entry{id}
            {
            }

            Pending(const Pending&) = delete;
            Pending(Pending&&) = delete;
            auto operator=(const Pending&) -> Pending& = delete;
            auto operator=(Pending&&) -> Pending& = delete;

            RenderList& list;
            RenderId entry;
            bool linked{};

            ~Pending()
            {
                if (!linked)
                {
                    CheckEntry(list.remove(entry));
                }
            }
        };

        Pending pending{items_, entry};

        if (auto valid = checkGroup(parent, "add"); !valid)
        {
            return std::unexpected{std::move(valid.error())};
        }

        const auto id = state_->append(parent.slot_, entry);
        pending.linked = true;
        const auto& node = state_->nodes[id.slot_];

        if (node.world != Transform2D{})
        {
            CheckEntry(items_.setTransform(entry, node.world));
        }

        if (!node.effective)
        {
            CheckEntry(items_.setVisible(entry, false));
        }

        state_->orderSubtree(items_, id.slot_);

        if (state_->needsDescription())
        {
            State::publish(items_, state_);
        }

        return id;
    }

    auto Scene::renderId(NodeId id) const -> std::expected<RenderId, Error>
    {
        if (!contains(id))
        {
            return InvalidNode("update");
        }

        const auto& node = state_->nodes[id.slot_];

        if (!node.entry)
        {
            return InvalidOperation("update", "requires a leaf");
        }

        return *node.entry;
    }

    auto Scene::finishUpdate(NodeId id, std::expected<void, Error> result) const -> std::expected<void, Error>
    {
        if (!contains(id))
        {
            return InvalidNode("update");
        }

        if (result)
        {
            auto& node = state_->nodes[id.slot_];
            const auto previous = std::exchange(node.cachedBounds, {});
            auto& cache = state_->pickIndex;

            // A repaint can change the capture while preserving the same picking geometry.
            if (cache && cache->revision == state_->pickRevision && previous && node.entry
                && state_->leafBounds(items_, id.slot_, *node.entry) == *previous)
            {
                ++cache->revision;
            }

            ++state_->pickRevision;
        }

        return result;
    }

    auto Scene::setTransform(NodeId id, Transform2D local) -> std::expected<void, Error>
    {
        if (!contains(id))
        {
            return InvalidNode("setTransform");
        }

        const auto& node = state_->nodes[id.slot_];
        return state_->edit(items_, "setTransform", id.slot_, node.parent, local, node.visible);
    }

    auto Scene::setTransforms(std::span<const TransformEdit> edits) -> std::expected<void, Error>
    {
        if (std::empty(edits))
        {
            return {};
        }

        if (!state_)
        {
            return InvalidNode("setTransforms");
        }

        // Reset the scratch lookup on entry so a failed attempt cannot affect a retry.
        auto& state = *state_;
        state.pending.assign(std::size(state.nodes), State::End);

        for (auto&& [i, edit] : std::views::zip(std::views::iota(0UZ), edits))
        {
            if (!contains(edit.id))
            {
                return InvalidNode("setTransforms");
            }

            if (!Finite(edit.local))
            {
                return std::unexpected{
                    Error{.code = ErrorCode::InvalidTransform, .message = "Scene::setTransforms requires finite local transforms"}};
            }

            const auto index = edit.id.slot_;
            state.pending[index] = state.nodes[index].local == edit.local ? State::End : i;
        }

        if (!state.stageBatch(edits))
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidTransform, .message = "Scene::setTransforms requires finite world transforms"}};
        }

        // No allocation or callbacks after validation. A changed local still
        // matters when a singular parent leaves the world matrix unchanged.
        for (const auto& edit : edits)
        {
            state.nodes[edit.id.slot_].local = edit.local;
        }

        state.commit(items_);
        return {};
    }

    auto Scene::setViewport(NodeId group, std::optional<Viewport> viewport) -> std::expected<void, Error>
    {
        if (auto valid = checkGroup(group, "setViewport"); !valid)
        {
            return valid;
        }

        if (viewport
            && (!std::isfinite(viewport->position.x) || !std::isfinite(viewport->position.y) || (viewport->mask && !viewport->mask->finite())))
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidClip, .message = "Scene::setViewport requires a finite position and mask"}};
        }

        const auto& node = state_->nodes[group.slot_];

        if (node.viewport == viewport)
        {
            return {};
        }

        // Entering or leaving a viewport can expose an overflow anywhere below it.
        // Stage every affected matrix before publishing either the edit or the view.
        if (node.viewport.has_value() != viewport.has_value() && node.parent != State::End && state_->nodes[node.parent].world != Transform2D{})
        {
            if (!state_->stage(group.slot_, node.parent, node.local, node.visible, viewport.has_value()))
            {
                return std::unexpected{Error{.code = ErrorCode::InvalidTransform, .message = "Scene::setViewport requires finite world transforms"}};
            }

            state_->commit(items_);
        }

        State::setView(items_, state_, group.slot_, viewport, node.camera, node.shader, node.blend);
        return {};
    }

    auto Scene::setCamera(NodeId group, std::optional<Camera> camera) -> std::expected<void, Error>
    {
        if (auto valid = checkGroup(group, "setCamera"); !valid)
        {
            return valid;
        }

        if (camera
            && (!std::isfinite(camera->zoom) || camera->zoom <= 0 || !std::isfinite(camera->rotation)
                || (camera->position && (!std::isfinite(camera->position->x) || !std::isfinite(camera->position->y)))))
        {
            return std::unexpected{
                Error{.code = ErrorCode::InvalidTransform, .message = "Scene::setCamera requires a finite pose and positive zoom"}};
        }

        const auto& node = state_->nodes[group.slot_];

        if (node.camera != camera)
        {
            State::setView(items_, state_, group.slot_, node.viewport, camera, node.shader, node.blend);
        }

        return {};
    }

    auto Scene::setShader(NodeId id, std::optional<ShaderBinding> shader) -> std::expected<void, Error>
    {
        if (!contains(id))
        {
            return InvalidNode("setShader");
        }

        const auto& node = state_->nodes[id.slot_];

        if (node.shader != shader)
        {
            State::setView(items_, state_, id.slot_, node.viewport, node.camera, std::move(shader), node.blend);
        }

        return {};
    }

    auto Scene::setBlend(NodeId id, std::optional<BlendMode> blend) -> std::expected<void, Error>
    {
        if (!contains(id))
        {
            return InvalidNode("setBlend");
        }

        if (blend && !detail::IsRecognized(*blend))
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidBlendMode, .message = "Scene::setBlend requires a recognized blend mode"}};
        }

        const auto& node = state_->nodes[id.slot_];

        if (node.blend != blend)
        {
            State::setView(items_, state_, id.slot_, node.viewport, node.camera, node.shader, blend);
        }

        return {};
    }

    auto Scene::setRenderOrder(NodeId group, RenderOrder order) -> std::expected<void, Error>
    {
        if (auto valid = checkGroup(group, "setRenderOrder"); !valid)
        {
            return valid;
        }

        if (order != RenderOrder::Painter && order != RenderOrder::Optimized)
        {
            return InvalidOperation("setRenderOrder", "requires a recognized render order");
        }

        auto& node = state_->nodes[group.slot_];

        if (node.renderOrder == order)
        {
            return {};
        }

        node.renderOrder = order;

        if (order == RenderOrder::Optimized)
        {
            ++state_->optimizedCount;
        }
        else
        {
            --state_->optimizedCount;
        }

        State::publish(items_, state_);
        return {};
    }

    auto Scene::setVisible(NodeId id, bool visible) -> std::expected<void, Error>
    {
        if (!contains(id))
        {
            return InvalidNode("setVisible");
        }

        const auto& node = state_->nodes[id.slot_];

        if (node.visible == visible)
        {
            return {};
        }

        auto result = state_->edit(items_, "setVisible", id.slot_, node.parent, node.local, visible);

        if (result && state_->needsDescription())
        {
            State::publish(items_, state_);
        }

        return result;
    }

    auto Scene::moveBefore(NodeId id, std::optional<NodeId> before) -> std::expected<void, Error>
    {
        if (!contains(id) || (before && !contains(*before)))
        {
            return InvalidNode("moveBefore");
        }

        const auto& node = state_->nodes[id.slot_];
        const auto parent = node.parent;

        if (parent == State::End || (before && state_->nodes[before->slot_].parent != parent))
        {
            return InvalidOperation("moveBefore", "can only reorder siblings below the root");
        }

        const auto target = before ? before->slot_ : State::End;

        if (id.slot_ != target && node.next != target)
        {
            state_->unlink(id.slot_);
            state_->link(id.slot_, parent, target);
            ++state_->pickRevision;
            state_->orderSubtree(items_, id.slot_);

            if (state_->needsDescription())
            {
                State::publish(items_, state_);
            }
        }

        return {};
    }

    auto Scene::reparent(NodeId id, NodeId parent) -> std::expected<void, Error>
    {
        if (!contains(id))
        {
            return InvalidNode("reparent");
        }

        if (auto valid = checkGroup(parent, "reparent"); !valid)
        {
            return valid;
        }

        if (id.slot_ == State::Root)
        {
            return InvalidOperation("reparent", "cannot move the root");
        }

        const auto& node = state_->nodes[id.slot_];

        if (node.parent == parent.slot_)
        {
            return {};
        }

        for (auto current = parent.slot_; current != State::End; current = state_->nodes[current].parent)
        {
            if (current == id.slot_)
            {
                return InvalidOperation("reparent", "would create a cycle");
            }
        }

        auto result = state_->edit(items_, "reparent", id.slot_, parent.slot_, node.local, node.visible);

        if (result && state_->needsDescription())
        {
            State::publish(items_, state_);
        }

        return result;
    }

    auto Scene::remove(NodeId id) -> std::expected<void, Error>
    {
        if (!contains(id))
        {
            return InvalidNode("remove");
        }

        if (id.slot_ == State::Root)
        {
            return InvalidOperation("remove", "cannot remove the root");
        }

        const bool hadDescription = state_->needsDescription();
        state_->remove(items_, id.slot_);

        if (hadDescription)
        {
            State::publish(items_, state_);
        }

        return {};
    }

    auto Scene::clear() noexcept -> void
    {
        items_.clear();

        if (state_)
        {
            const auto generation = state_->nodes[State::Root].generation;
            state_->nodes.erase(std::next(std::begin(state_->nodes)), std::end(state_->nodes));
            state_->nodes[State::Root] = {};
            state_->nodes[State::Root].generation = generation;
            state_->changes.clear();
            state_->free = State::End;
            state_->count = 0;
            state_->pickIndex.reset();
            state_->viewCount = 0;
            state_->optimizedCount = 0;
            ++state_->membershipRevision;
            ++state_->pickRevision;
        }
    }

    auto Scene::node(NodeId id) const -> std::expected<NodeInfo, Error>
    {
        if (!contains(id))
        {
            return InvalidNode("node");
        }

        const auto& node = state_->nodes[id.slot_];
        return NodeInfo{.parent = state_->linkId(node.parent),
                        .firstChild = state_->linkId(node.first),
                        .nextSibling = state_->linkId(node.next),
                        .isGroup = !node.entry,
                        .localTransform = node.local,
                        .worldTransform = node.world,
                        .visible = node.visible,
                        .effectivelyVisible = node.effective,
                        .viewport = node.viewport,
                        .camera = node.camera,
                        .shader = node.shader,
                        .blend = node.blend,
                        .renderOrder = node.renderOrder};
    }

    auto Scene::children(NodeId parent) const -> std::expected<std::vector<NodeId>, Error>
    {
        if (!contains(parent))
        {
            return InvalidNode("children");
        }

        std::vector<NodeId> children;

        for (auto child = state_->nodes[parent.slot_].first; child != State::End; child = state_->nodes[child].next)
        {
            children.push_back(state_->id(child));
        }

        return children;
    }

    auto Scene::viewMapping(NodeId id, const ViewMapping& view) const -> std::expected<ViewMapping, Error>
    {
        if (!contains(id))
        {
            return InvalidNode("viewMapping");
        }

        const auto& node = state_->nodes[id.slot_];
        return state_->parentView(id.slot_, view).nested({.transform = node.world, .viewport = node.viewport, .camera = node.camera});
    }

    auto Scene::localBounds(NodeId leaf) const -> std::expected<Bounds, Error>
    {
        if (!contains(leaf))
        {
            return InvalidNode("localBounds");
        }

        const auto& node = state_->nodes[leaf.slot_];

        if (!node.entry)
        {
            return InvalidOperation("localBounds", "requires a leaf");
        }

        return state_->leafBounds(items_, leaf.slot_, *node.entry);
    }

    auto Scene::bounds(NodeId id, Size windowSize, const ViewMapping& view) const -> std::expected<Bounds, Error>
    {
        if (!contains(id))
        {
            return InvalidNode("bounds");
        }

        Bounds result;
        const auto includeLeaf = [&](std::size_t index, RenderId entry, const ViewMapping& mapping)
        {
            const auto box = state_->leafBounds(items_, index, entry);
            Include(result, mapping.toWindow(box, windowSize, state_->nodes[index].world));
            return false;
        };
        state_->visitLeaves(id.slot_, state_->parentView(id.slot_, view), includeLeaf);
        return result;
    }

    auto Scene::pick(Point position, Size windowSize, const ViewMapping& view, const std::function<bool(NodeId, Point)>& accepts) const
        -> std::optional<Pick>
    {
        if (empty())
        {
            return std::nullopt;
        }

        std::optional<Pick> result;
        std::vector<Pick> candidates;
        std::optional<std::size_t> boundary;
        std::optional<Point> point;
        const auto testLeaf = [&](std::size_t index, RenderId entry, const ViewMapping& mapping)
        {
            // All leaves sharing a view boundary use the same clip and camera.
            const auto& node = state_->nodes[index];

            if (boundary != node.viewParent)
            {
                boundary = node.viewParent;
                point = mapping.toLocal(position, windowSize);
            }

            const auto inverse = node.world.inverse();

            if (!point || !inverse)
            {
                return false;
            }

            const auto local = inverse->apply(*point);

            if (!state_->leafBounds(items_, index, entry).contains(local))
            {
                return false;
            }

            const Pick hit{.id = state_->id(index), .local = local};

            if (accepts)
            {
                candidates.push_back(hit);
                return false;
            }

            result = hit;
            return true;
        };
        const auto indexed = [&](std::size_t index, const ViewMapping& mapping)
        { std::ignore = testLeaf(index, *state_->nodes[index].entry, mapping); };

        if (!accepts || !state_->useIndex(items_, position, windowSize, view, indexed))
        {
            candidates.clear();
            boundary.reset();
            state_->visitLeaves(State::Root, view, testLeaf);
        }

        // Run application code outside the traversal so edits cannot invalidate links or references.
        for (const auto& candidate : candidates)
        {
            if (contains(candidate.id) && accepts(candidate.id, candidate.local) && contains(candidate.id))
            {
                return candidate;
            }
        }

        return result;
    }

    auto Scene::contains(NodeId id) const noexcept -> bool
    {
        return state_ && id.generation_ != 0 && id.slot_ < std::size(state_->nodes) && state_->nodes[id.slot_].generation == id.generation_;
    }

    auto Scene::size() const noexcept -> std::size_t
    {
        return state_ ? state_->count : 0;
    }

    auto Scene::empty() const noexcept -> bool
    {
        return size() == 0;
    }

    auto Scene::renderList() const noexcept -> const RenderList&
    {
        return items_;
    }
}

extern "C++" namespace fungl::detail
{
    namespace
    {
        struct QueryPoint
        {
            Point position;
            std::size_t index;
        };

        // Bounds of query points are inclusive and may have zero width or height.
        struct PointSet
        {
            Point low;
            Point high;
            std::span<QueryPoint> points;
            std::size_t left{};
            std::size_t next{}; // First node after this entire subtree.

            [[nodiscard]] auto outside(const Transform2D& inverse, Bounds box) const -> bool
            {
                return scene::Outside(low, high, inverse, box);
            }
        };

        auto Enclose(std::span<QueryPoint> points, std::size_t next) -> PointSet
        {
            PointSet node{.low = points.front().position, .high = points.front().position, .points = points, .next = next};

            for (const auto& point : points)
            {
                node.low.x = std::min(node.low.x, point.position.x);
                node.low.y = std::min(node.low.y, point.position.y);
                node.high.x = std::max(node.high.x, point.position.x);
                node.high.y = std::max(node.high.y, point.position.y);
            }

            return node;
        }

        // Build breadth first. Each left child continues at its sibling, each
        // right child at its parent's successor. Queries need no traversal stack.
        auto Partition(std::vector<PointSet>& tree, std::span<QueryPoint> points) -> void
        {
            constexpr auto leafSize = 8UZ;
            tree.push_back(Enclose(points, std::dynamic_extent));

            for (std::size_t i = 0; i < std::size(tree); ++i)
            {
                auto& node = tree[i];
                auto range = node.points;

                if (std::size(range) <= leafSize)
                {
                    continue;
                }

                const bool horizontal = node.high.x - node.low.x > node.high.y - node.low.y;
                const auto coordinate = [horizontal](const QueryPoint& point) { return horizontal ? point.position.x : point.position.y; };
                const auto middle = std::size(range) / 2;
                std::ranges::nth_element(range, std::begin(range) + std::ssize(range) / 2, {}, coordinate);
                const auto next = node.next;
                node.left = std::size(tree);
                tree.push_back(Enclose(range.first(middle), node.left + 1));
                tree.push_back(Enclose(range.subspan(middle), next));
            }
        }

        auto Collect(std::span<const PointSet> tree, const Transform2D& inverse, Bounds box, const auto& append) -> bool
        {
            const auto test = [&](const QueryPoint& point)
            {
                const auto local = inverse.apply(point.position);
                return box.contains(local) && append(point.index, local);
            };
            std::size_t current{};

            while (current != std::dynamic_extent)
            {
                const auto& node = tree[current];
                current = node.next;

                if (node.outside(inverse, box))
                {
                    continue;
                }

                if (node.left != 0)
                {
                    current = node.left;
                }
                else if (std::ranges::any_of(node.points, test))
                {
                    return true;
                }
            }

            return false;
        }
    }

    auto SceneQueries::candidates(const scene::Scene& scene, std::span<const Point> points, Size windowSize, const ViewMapping& view)
        -> std::optional<std::vector<std::vector<scene::Pick>>>
    {
        // Bound temporary storage even when every target is under every leaf. Nothing has
        // called the application's predicate yet, so a caller can safely retry point by point.
        constexpr auto budget = 65'536UZ;

        if (std::size(points) > budget)
        {
            return std::nullopt;
        }

        std::vector<std::vector<scene::Pick>> result(std::size(points));

        if (scene.empty() || std::empty(points))
        {
            return result;
        }

        std::optional<std::size_t> boundary;
        std::vector<QueryPoint> projected;
        std::vector<PointSet> tree;
        std::size_t total{};
        const auto visit = [&](std::size_t index, RenderId entry, const ViewMapping& mapping)
        {
            const auto& node = scene.state_->nodes[index];

            if (boundary != node.viewParent)
            {
                boundary = node.viewParent;
                tree.clear();
                projected.clear();

                for (auto&& [i, position] : std::views::zip(std::views::iota(0UZ), points))
                {
                    if (const auto local = mapping.toLocal(position, windowSize))
                    {
                        projected.push_back({.position = *local, .index = i});
                    }
                }

                if (!std::empty(projected))
                {
                    Partition(tree, projected);
                }
            }

            const auto inverse = node.world.inverse();

            if (std::empty(tree) || !inverse)
            {
                return false;
            }

            const auto box = scene.state_->leafBounds(scene.items_, index, entry);
            const auto append = [&](std::size_t i, Point local)
            {
                if (++total > budget)
                {
                    return true;
                }

                result[i].push_back({.id = scene.state_->id(index), .local = local});
                return false;
            };

            return !box.empty() && Collect(tree, *inverse, box, append);
        };
        scene.state_->visitLeaves(scene::Scene::State::Root, view, visit);

        if (total > budget)
        {
            return std::nullopt;
        }

        return result;
    }

    auto SceneQueries::membership(const scene::Scene& scene) noexcept -> SceneVersion
    {
        const auto& state = scene.state_;
        return state ? SceneVersion{.root = state->id(scene::Scene::State::Root), .revision = state->membershipRevision} : SceneVersion{};
    }

    auto SceneQueries::picking(const scene::Scene& scene) noexcept -> SceneVersion
    {
        const auto& state = scene.state_;
        return state ? SceneVersion{.root = state->id(scene::Scene::State::Root), .revision = state->pickRevision} : SceneVersion{};
    }
}
