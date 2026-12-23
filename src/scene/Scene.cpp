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

    struct Scene::State
    {
        static constexpr auto Root = 0UZ;
        static constexpr auto End = std::numeric_limits<std::size_t>::max();

        struct Node
        {
            std::uint64_t generation{};
            std::size_t parent{End};
            std::size_t first{End};
            std::size_t last{End};
            std::size_t previous{End};
            std::size_t next{End}; // Next free slot while vacant.
            std::optional<RenderId> entry;
            Transform2D local;
            Transform2D world;
            bool visible{true};
            bool effective{true};
        };

        struct Change
        {
            std::size_t index;
            Transform2D world;
            bool effective;
        };

        std::vector<Node> nodes;
        std::vector<Change> changes;
        std::size_t free{End};
        std::size_t count{};

        State() : nodes(1)
        {
            nodes[Root].generation = NextGeneration();
        }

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

        auto link(std::size_t index, std::size_t parent, std::size_t before) noexcept -> void
        {
            auto& node = nodes[index];
            auto& previous = before == End ? nodes[parent].last : nodes[before].previous;
            node.parent = parent;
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

        // Stage in parent-first order. The scratch array is also the work queue,
        // so deep trees need no recursion. Copy a parent before the queue grows.
        [[nodiscard]] auto stage(std::size_t index, std::size_t parent, const Transform2D& local, bool visible) -> bool
        {
            changes.clear();
            const auto world = parent == End ? local : nodes[parent].world * local;

            if (!Finite(world))
            {
                return false;
            }

            changes.push_back({.index = index, .world = world, .effective = visible && (parent == End || nodes[parent].effective)});

            for (std::size_t i = 0; i < std::size(changes); ++i)
            {
                const auto change = changes[i];

                for (auto child = nodes[change.index].first; child != End; child = nodes[child].next)
                {
                    const auto& node = nodes[child];
                    const auto composed = change.world * node.local;

                    if (!Finite(composed))
                    {
                        return false;
                    }

                    changes.push_back({.index = child, .world = composed, .effective = change.effective && node.visible});
                }
            }

            return true;
        }

        [[nodiscard]] auto edit(RenderList& list, std::string_view operation, std::size_t index, std::size_t parent, Transform2D local, bool visible)
            -> std::expected<void, Error>
        {
            auto& node = nodes[index];

            if (node.parent == parent && node.local == local && node.visible == visible)
            {
                return {};
            }

            if (!Finite(local) || !stage(index, parent, local, visible))
            {
                return std::unexpected{Error{.code = ErrorCode::InvalidTransform,
                                             .message = std::format("Scene::{} requires finite local and world transforms", operation)}};
            }

            if (node.parent != parent)
            {
                unlink(index);
                link(index, parent, End);
                orderSubtree(list, index);
            }

            // Keep local edits even when a singular or hidden parent masks them.
            node.local = local;
            node.visible = visible;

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

            return {};
        }

        // Detach once, then prune the first remaining branch bottom-up. The
        // detached node's missing parent marks the end of this traversal.
        auto remove(RenderList& list, std::size_t index) -> void
        {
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
            state_ = std::make_unique<State>();
        }

        return state_->id(State::Root);
    }

    auto Scene::checkParent(NodeId parent, std::string_view operation) const -> std::expected<void, Error>
    {
        if (!contains(parent))
        {
            return InvalidNode(operation);
        }

        if (state_->nodes[parent.slot_].entry)
        {
            return InvalidOperation(operation, "requires a group as parent");
        }

        return {};
    }

    auto Scene::addGroup(NodeId parent) -> std::expected<NodeId, Error>
    {
        if (auto valid = checkParent(parent, "addGroup"); !valid)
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

        if (auto valid = checkParent(parent, "add"); !valid)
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

    auto Scene::setVisible(NodeId id, bool visible) -> std::expected<void, Error>
    {
        if (!contains(id))
        {
            return InvalidNode("setVisible");
        }

        const auto& node = state_->nodes[id.slot_];
        return state_->edit(items_, "setVisible", id.slot_, node.parent, node.local, visible);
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
            state_->orderSubtree(items_, id.slot_);
        }

        return {};
    }

    auto Scene::reparent(NodeId id, NodeId parent) -> std::expected<void, Error>
    {
        if (!contains(id))
        {
            return InvalidNode("reparent");
        }

        if (auto valid = checkParent(parent, "reparent"); !valid)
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

        return state_->edit(items_, "reparent", id.slot_, parent.slot_, node.local, node.visible);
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

        state_->remove(items_, id.slot_);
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
                        .effectivelyVisible = node.effective};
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
