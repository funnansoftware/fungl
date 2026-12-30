module fungl.scene;

import std;
import fungl;

#ifdef FUNGL_SCENE_BATCH_TESTS
#include "SceneBatch.h"
#endif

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
            std::size_t first{End};
            std::size_t last{End};
            std::size_t previous{End};
            std::size_t next{End}; // Next free slot while vacant.
            std::optional<RenderId> entry;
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

        std::vector<Node> nodes;
        std::vector<Change> changes;
        std::size_t free{End};
        std::size_t count{};
        std::size_t viewCount{};
        std::size_t optimizedCount{};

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

        static auto setView(RenderList& list, const std::shared_ptr<State>& state, std::size_t slot, std::optional<Viewport> viewport,
                            std::optional<Camera> camera, std::optional<ShaderBinding> shader, std::optional<BlendMode> blend) noexcept -> void
        {
            auto& node = state->nodes[slot];
            const bool hadView = node.hasView();
            node.viewport = viewport;
            node.camera = camera;
            node.shader = std::move(shader);
            node.blend = blend;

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

        using SceneViews::localBounds;

        // Node::world already includes every model transform up to the nearest viewport.
        // Only camera and viewport overrides need to be replayed for a query.
        [[nodiscard]] auto parentView(std::size_t index, ViewMapping view) const -> ViewMapping
        {
            std::vector<std::size_t> ancestors;

            for (auto parent = nodes[index].parent; parent != End; parent = nodes[parent].parent)
            {
                if (nodes[parent].viewport || nodes[parent].camera)
                {
                    ancestors.push_back(parent);
                }
            }

            for (const auto parent : ancestors | std::views::reverse)
            {
                view = view.nested({.viewport = nodes[parent].viewport, .camera = nodes[parent].camera});
            }

            return view;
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
            for (std::size_t i = 0; i < std::size(changes); ++i)
            {
                const auto change = changes[i];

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

#ifdef FUNGL_SCENE_BATCH_TESTS
        // Slot to final edit. Reset on entry so a failed attempt cannot affect a retry.
        std::vector<std::size_t> pending;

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

        [[nodiscard]] auto stageBatch(std::span<const test::TransformEdit> edits) -> bool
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

        [[nodiscard]] auto setTransforms(Scene& scene, std::span<const test::TransformEdit> edits) -> std::expected<void, Error>
        {
            pending.assign(std::size(nodes), End);

            for (auto&& [i, edit] : std::views::zip(std::views::iota(0UZ), edits))
            {
                if (!scene.contains(edit.id))
                {
                    return InvalidNode("setTransforms");
                }

                if (!Finite(edit.local))
                {
                    return std::unexpected{
                        Error{.code = ErrorCode::InvalidTransform, .message = "Scene::setTransforms requires finite local transforms"}};
                }

                const auto index = edit.id.slot_;
                pending[index] = nodes[index].local == edit.local ? End : i;
            }

            if (!stageBatch(edits))
            {
                return std::unexpected{
                    Error{.code = ErrorCode::InvalidTransform, .message = "Scene::setTransforms requires finite world transforms"}};
            }

            // No allocation or callbacks after validation. A changed local still
            // matters when a singular parent leaves the world matrix unchanged.
            for (const auto& edit : edits)
            {
                nodes[edit.id.slot_].local = edit.local;
            }

            commit(scene.items_);
            return {};
        }
#endif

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

    auto Scene::setViewport(NodeId group, std::optional<Viewport> viewport) -> std::expected<void, Error>
    {
        if (auto valid = checkGroup(group, "setViewport"); !valid)
        {
            return valid;
        }

        if (viewport && (!std::isfinite(viewport->position.x) || !std::isfinite(viewport->position.y)))
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidClip, .message = "Scene::setViewport requires a finite position"}};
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
            state_->viewCount = 0;
            state_->optimizedCount = 0;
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

        return State::localBounds(items_, *node.entry);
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
            const auto box = State::localBounds(items_, entry);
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
        const auto testLeaf = [&](std::size_t index, RenderId entry, const ViewMapping& mapping)
        {
            const auto point = mapping.toLocal(position, windowSize);
            const auto inverse = state_->nodes[index].world.inverse();

            if (!point || !inverse)
            {
                return false;
            }

            const auto local = inverse->apply(*point);

            if (!State::localBounds(items_, entry).contains(local))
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
        state_->visitLeaves(State::Root, view, testLeaf);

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

#ifdef FUNGL_SCENE_BATCH_TESTS
namespace fungl::detail
{
    struct SceneTestAccess
    {
        [[nodiscard]] static auto setTransforms(scene::Scene& tree, std::span<const test::TransformEdit> edits) -> std::expected<void, Error>
        {
            if (std::empty(edits))
            {
                return {};
            }

            if (!tree.state_)
            {
                return scene::InvalidNode("setTransforms");
            }

            return tree.state_->setTransforms(tree, edits);
        }
    };
}

namespace test
{
    extern "C++" auto SetTransforms(fungl::scene::Scene& scene, std::span<const TransformEdit> edits) -> std::expected<void, fungl::Error>
    {
        return fungl::detail::SceneTestAccess::setTransforms(scene, edits);
    }
}
#endif
