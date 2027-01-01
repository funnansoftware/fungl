module fungl.ui;

import std;
import fungl;
import fungl.scene;
import :registry;

extern "C++" namespace fungl::ui
{
    auto Record::flags(Target target) const -> EnumFlags<ControlFlags>
    {
        auto result = data.effectiveFlags;

        if (target.item)
        {
            result.set(choices()->items[*target.item].flags);
        }

        return result;
    }

    auto Registry::part(Target target) -> Part&
    {
        return at(target.id).parts[target.item.value_or(0)];
    }

    namespace
    {
        auto Include(Bounds& box, Bounds other) -> void
        {
            if (other.empty())
            {
                return;
            }

            if (box.empty())
            {
                box = other;
                return;
            }

            box = {.left = std::min(box.left, other.left),
                   .top = std::min(box.top, other.top),
                   .right = std::max(box.right, other.right),
                   .bottom = std::max(box.bottom, other.bottom)};
        }

        // Subtract solid descendants in layout coordinates, before a rotation can enlarge their projected boxes.
        auto Covered(Registry& registry, Target target, const View& view) -> bool
        {
            const auto& entry = registry.at(target.id);

            if (std::empty(entry.children))
            {
                return false;
            }

            const auto& leaf = registry.part(target);
            auto mapping = registry.scene.viewMapping(leaf.hit, view.mapping);

            if (!mapping)
            {
                return true;
            }

            std::vector remaining{leaf.box};
            std::vector<Bounds> next;
            const Point origin{.x = entry.box.left - entry.absolute.left, .y = entry.box.top - entry.absolute.top};

            for (auto id : registry.descendants(target.id))
            {
                const auto& child = registry.at(id);

                if (id == target.id || !child.placed || !child.solid() || !registry.under(id, target.id, true))
                {
                    continue;
                }

                const Point offset = origin + Point{.x = child.absolute.left - child.box.left, .y = child.absolute.top - child.box.top};

                for (const auto& item : child.parts)
                {
                    const auto& local = item.box;
                    const Bounds obstacle{.left = local.left + offset.x,
                                          .top = local.top + offset.y,
                                          .right = local.right + offset.x,
                                          .bottom = local.bottom + offset.y};
                    next.clear();

                    for (auto box : remaining)
                    {
                        const auto overlap = box.intersection(obstacle);

                        if (overlap.empty())
                        {
                            next.push_back(box);
                            continue;
                        }

                        const auto keep = [&](Bounds strip)
                        {
                            if (!strip.empty() && !mapping->toWindow(strip, view.size).empty())
                            {
                                next.push_back(strip);
                            }
                        };
                        keep({.left = box.left, .top = box.top, .right = overlap.left, .bottom = box.bottom});
                        keep({.left = overlap.right, .top = box.top, .right = box.right, .bottom = box.bottom});
                        keep({.left = overlap.left, .top = box.top, .right = overlap.right, .bottom = overlap.top});
                        keep({.left = overlap.left, .top = overlap.bottom, .right = overlap.right, .bottom = box.bottom});
                    }

                    remaining.swap(next);

                    if (std::empty(remaining))
                    {
                        return true;
                    }
                }
            }

            return false;
        }
    }

    auto Registry::blocked(ControlId id) const -> bool
    {
        for (auto next = std::optional{id}; next; next = at(*next).data.parent)
        {
            if (at(*next).failed)
            {
                return true;
            }
        }

        return false;
    }

    namespace
    {
        auto AcceptHit(Registry& registry, scene::NodeId node, Point local, std::optional<Target> center, bool& consulted) -> bool
        {
            if (const auto found = registry.hits.find(node); found != std::end(registry.hits))
            {
                const auto target = found->second;

                if (!registry.contains(target.id))
                {
                    return false;
                }

                if (center == target)
                {
                    return true;
                }

                if (center && target.id != center->id && registry.under(target.id, center->id, true))
                {
                    return false;
                }

                return registry.at(target.id).solid();
            }

            if (!registry.accepts || registry.drawings.contains(node))
            {
                return false;
            }

            // A button's icon is part of that button. A panel's content can have its own hit policy.
            if (!std::empty(registry.contents))
            {
                for (auto parent = registry.scene.node(node); parent && parent->parent; parent = registry.scene.node(*parent->parent))
                {
                    if (auto group = registry.contents.find(*parent->parent);
                        group != std::end(registry.contents) && registry.at(group->second).interactive())
                    {
                        return false;
                    }
                }
            }

            consulted = true;
            return registry.accepts(node, local);
        }
    }

    auto Registry::pick(Point position, const View& view, std::optional<Target> center, std::optional<std::span<const scene::Pick>> candidates)
        -> std::expected<PickResult, Error>
    {
        const CallbackGuard guard{*this};
        bool consulted{};
        const auto accept = [&](scene::NodeId node, Point local) { return AcceptHit(*this, node, local, center, consulted); };
        std::optional<scene::Pick> hit;

        try
        {
            if (candidates)
            {
                // Preserve Scene::pick's snapshot for this point, including a predicate
                // that removes its own leaf or a later candidate during dispatch.
                for (const auto& candidate : *candidates)
                {
                    if (scene.contains(candidate.id) && accept(candidate.id, candidate.local) && scene.contains(candidate.id))
                    {
                        hit = candidate;
                        break;
                    }
                }
            }
            else
            {
                hit = scene.pick(position, view.size, view.mapping, std::cref(accept));
            }
        }
        catch (...)
        {
            return Invalid("pick", "the application hit test threw an exception");
        }

        if (callbackError)
        {
            return std::unexpected{std::move(*callbackError)};
        }

        // An application predicate may depend on state outside the scene. Only
        // remember ordinary hits and misses decided entirely by the registry.
        if (!center && !consulted)
        {
            hoverCache = Hover{.scene = detail::SceneQueries::picking(scene),
                               .position = position,
                               .size = view.size,
                               .mapping = view.mapping,
                               .target = std::nullopt};
        }

        if (!hit)
        {
            return PickResult{};
        }

        if (const auto found = hits.find(hit->id); found != std::end(hits))
        {
            const auto target = found->second;

            if (!contains(target.id))
            {
                layoutReady = false;
                pending = true;
                return PickResult{};
            }

            if (!center && !consulted)
            {
                hoverCache->target = target;
            }

            const auto box = part(target).box;
            const bool enabled = at(target.id).flags(target).empty() && !blocked(target.id);
            return PickResult{.control = ControlHit{.target = target, .local = hit->local - Point{.x = box.left, .y = box.top}, .enabled = enabled}};
        }

        return PickResult{.hit = hit};
    }

    namespace
    {
        auto Center(Bounds box) -> Point
        {
            return {.x = std::midpoint(box.left, box.right), .y = std::midpoint(box.top, box.bottom)};
        }

        auto Project(Registry& registry, Target target, const View& view) -> std::expected<Bounds, Error>
        {
            if (!registry.contains(target.id) || registry.blocked(target.id) || !registry.at(target.id).placed || registry.part(target).box.empty())
            {
                return Bounds{};
            }

            return registry.scene.bounds(registry.part(target).hit, view.size, view.mapping);
        }

        auto CheckCenter(Registry& registry, Target target, Bounds box, const View& view, std::optional<std::span<const scene::Pick>> candidates = {})
            -> std::expected<Bounds, Error>
        {
            auto front = registry.pick(Center(box), view, target, candidates);

            if (!front)
            {
                return std::unexpected{std::move(front.error())};
            }

            if (!front->control || front->control->target != target || Covered(registry, target, view))
            {
                return Bounds{};
            }

            return box;
        }
    }

    auto Registry::exposed(Target target, const View& view) -> std::expected<Bounds, Error>
    {
        auto box = Project(*this, target, view);

        if (!box || box->empty())
        {
            return box;
        }

        return CheckCenter(*this, target, *box, view);
    }

    auto Registry::eligible(Target target, const View& view) -> std::expected<bool, Error>
    {
        if (!at(target.id).flags(target).empty())
        {
            return false;
        }

        return exposed(target, view).transform([](Bounds box) { return !box.empty(); });
    }

    namespace
    {
        auto RecheckFocus(Registry& registry, const View& view) -> std::expected<void, Error>
        {
            auto& focused = registry.input.focused;

            if (registry.restoring)
            {
                focused = std::exchange(registry.saved, {});
                registry.restoring = false;
            }

            if (const auto next = std::exchange(registry.selectionFocus, {}); next && focused && next->id == focused->id)
            {
                auto allowed = registry.eligible(*next, view);

                if (!allowed)
                {
                    return std::unexpected{std::move(allowed.error())};
                }

                if (*allowed)
                {
                    focused = registry.cursor = next;
                }
            }

            if (focused)
            {
                auto allowed = registry.eligible(*focused, view);

                if (!allowed)
                {
                    return std::unexpected{std::move(allowed.error())};
                }

                if (!*allowed)
                {
                    focused.reset();
                }
            }

            return {};
        }
    }

    auto Registry::recheck(const View& view, bool hover) -> std::expected<void, Error>
    {
        cancelUnavailable();

        if (auto checked = RecheckFocus(*this, view); !checked)
        {
            return checked;
        }

        if (active && active->kind == Sequence::Kind::Key && input.focused != input.pressed)
        {
            cancelPress();
        }

        const bool captured = active && active->kind != Sequence::Kind::Key;

        if (captured && input.pressed)
        {
            auto box = scene.bounds(part(*input.pressed).hit, view.size, view.mapping);

            if (!box || box->empty())
            {
                cancelPress();
            }
        }

        const auto position = active && active->kind == Sequence::Kind::Touch ? std::optional{pointer} : mouse;

        if (!hover || !position)
        {
            return {};
        }

        if (hoverCache && hoverCache->position == *position && hoverCache->size == view.size && hoverCache->mapping == view.mapping
            && hoverCache->scene == detail::SceneQueries::picking(scene))
        {
            input.hovered = hoverCache->target;
        }
        else
        {
            auto front = pick(*position, view);

            if (!front)
            {
                return std::unexpected{std::move(front.error())};
            }

            input.hovered = front->control ? std::optional{front->control->target} : std::nullopt;
        }

        if (captured && active)
        {
            input.armed = input.hovered == input.pressed;
        }

        return {};
    }

    auto Controls::setHitTest(std::function<bool(scene::NodeId, Point)> accepts) -> std::expected<void, Error>
    {
        if (state_->callback)
        {
            return Invalid("setHitTest", "cannot replace a callback during dispatch");
        }

        state_->hoverCache.reset();
        state_->accepts = std::move(accepts);
        return {};
    }

    namespace
    {
        using BranchBounds = std::unordered_map<ControlId, Bounds>;

        auto ItemRole(const Record& record) -> Role
        {
            if (const auto* choices = record.choices())
            {
                return choices->mode == ChoiceMode::Radio ? Role::RadioButton : Role::ToggleButton;
            }

            if (record.kind == PaintKind::Toggle)
            {
                return Role::ToggleButton;
            }

            return record.kind == PaintKind::Label ? Role::Label : Role::Button;
        }

        auto Node(const Registry& registry, Target target, Role role, Bounds bounds = {}) -> AccessibleNode
        {
            const auto& record = registry.at(target.id);
            EnumFlags<AccessibleState> state;

            if (record.flags(target).test(ControlFlags::Disabled))
            {
                state.set(AccessibleState::Disabled);
            }

            if (registry.input.focused == target)
            {
                state.set(AccessibleState::Focused);
            }

            if (role == Role::RadioButton || role == Role::ToggleButton)
            {
                state.set(AccessibleState::Checkable);

                if (record.checked(target))
                {
                    state.set(AccessibleState::Checked);
                }
            }

            return {.target = target, .parent = {}, .role = role, .name = std::string{record.name(target)}, .bounds = bounds, .state = state};
        }

        struct SnapshotPicks
        {
            detail::SceneVersion version;
            std::vector<std::pair<Target, Bounds>> targets;
            std::vector<std::vector<scene::Pick>> candidates;
            std::size_t cursor{};

            auto exposed(Registry& registry, Target target, const View& view) -> std::expected<Bounds, Error>
            {
                // If a predicate edited the scene, subsequent centers need fresh bounds and picks.
                if (cursor >= std::size(targets) || targets[cursor].first != target || version != detail::SceneQueries::picking(registry.scene))
                {
                    return registry.exposed(target, view);
                }

                const auto i = cursor++;
                return CheckCenter(registry, target, targets[i].second, view, candidates[i]);
            }
        };

        auto PreparePicks(Registry& registry, const View& view) -> SnapshotPicks
        {
            SnapshotPicks batch;
            std::vector<Point> centers;

            for (auto id : registry.order)
            {
                const auto& record = registry.at(id);

                if (!record.kind || record.kind == PaintKind::Panel)
                {
                    continue;
                }

                for (const auto& leaf : record.parts)
                {
                    if (std::empty(record.name(leaf.target)))
                    {
                        continue;
                    }

                    auto box = Project(registry, leaf.target, view);

                    if (!box)
                    {
                        // Replay normally so earlier callbacks still run before the error.
                        return {};
                    }

                    if (!box->empty())
                    {
                        batch.targets.emplace_back(leaf.target, *box);
                        centers.push_back(Center(*box));
                    }
                }
            }

            if (std::size(centers) < 2)
            {
                return {};
            }

            auto candidates = detail::SceneQueries::candidates(registry.scene, centers, view.size, view.mapping);

            if (!candidates)
            {
                return {};
            }

            batch.version = detail::SceneQueries::picking(registry.scene);
            batch.candidates = std::move(*candidates);
            return batch;
        }

        auto AppendNodes(Registry& registry, const Record& record, const View& view, SnapshotPicks& picks, std::vector<AccessibleNode>& nodes,
                         BranchBounds& branches) -> std::expected<void, Error>
        {
            if (!record.kind || record.kind == PaintKind::Panel)
            {
                if (!std::empty(record.data.name))
                {
                    nodes.push_back(Node(registry, record.id, Role::Group));
                }

                return {};
            }

            const auto role = ItemRole(record);
            const auto parent = std::size(nodes);
            const bool group = record.choices() != nullptr;

            if (group)
            {
                nodes.push_back(Node(registry, record.id, role == Role::RadioButton ? Role::RadioGroup : Role::Group));
            }

            for (const auto& leaf : record.parts)
            {
                if (std::empty(record.name(leaf.target)))
                {
                    continue;
                }

                auto box = picks.exposed(registry, leaf.target, view);

                if (!box)
                {
                    registry.cancelPress();
                    return std::unexpected{std::move(box.error())};
                }

                if (box->empty())
                {
                    continue;
                }

                nodes.push_back(Node(registry, leaf.target, role, *box));
                Include(branches[record.id], *box);

                if (group)
                {
                    Include(nodes[parent].bounds, *box);
                }
            }

            return {};
        }

        auto LinkNodes(const Registry& registry, std::vector<AccessibleNode>& nodes, BranchBounds& branches) -> void
        {
            for (auto id : registry.order | std::views::reverse)
            {
                if (const auto parent = registry.at(id).data.parent; parent && branches.contains(id))
                {
                    const auto box = branches[id];
                    Include(branches[*parent], box);
                }
            }

            std::unordered_set<ControlId> exposed;

            for (auto& node : nodes)
            {
                const auto id = node.target.id;
                const auto& entry = registry.at(id);

                if (node.role == Role::Group && entry.choices() == nullptr)
                {
                    node.bounds = branches[id];
                }

                if (node.bounds.empty() || !registry.contains(id))
                {
                    continue;
                }

                if (node.target.item)
                {
                    node.parent = Target{.id = id};
                    continue;
                }

                exposed.insert(id);

                for (auto ancestor = entry.data.parent; ancestor; ancestor = registry.at(*ancestor).data.parent)
                {
                    if (exposed.contains(*ancestor))
                    {
                        node.parent = Target{.id = *ancestor};
                        break;
                    }
                }
            }

            std::erase_if(nodes, [&](const auto& node) { return node.bounds.empty() || !registry.contains(node.target.id); });
        }
    }

    auto Controls::accessibility(const View& view) -> std::expected<std::vector<AccessibleNode>, Error>
    {
        auto& registry = *state_;

        if (auto valid = registry.checking("accessibility"); !valid)
        {
            return std::unexpected{std::move(valid.error())};
        }

        if (auto ready = layout(view); !ready)
        {
            return std::unexpected{std::move(ready.error())};
        }

        auto picks = PreparePicks(registry, view);
        std::vector<AccessibleNode> nodes;
        BranchBounds branches;

        for (auto id : registry.order)
        {
            if (id == root() || registry.blocked(id) || !contains(id))
            {
                continue;
            }

            if (auto result = AppendNodes(registry, registry.at(id), view, picks, nodes, branches); !result)
            {
                return std::unexpected{std::move(result.error())};
            }
        }

        LinkNodes(registry, nodes, branches);
        return nodes;
    }
}
