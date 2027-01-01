module fungl.ui;

import std;
import fungl;
import fungl.scene;
import :registry;

extern "C++" namespace fungl::ui
{
    namespace
    {
        auto NextGeneration() -> std::uint64_t
        {
            static std::atomic<std::uint64_t> next{1};
            auto value = next.load(std::memory_order_relaxed);

            while (value != std::numeric_limits<std::uint64_t>::max())
            {
                if (next.compare_exchange_weak(value, value + 1, std::memory_order_relaxed))
                {
                    return value;
                }
            }

            throw std::length_error{"Control ID space exhausted"};
        }

        struct Empty
        {
            auto draw(DrawList& /*list*/) const -> void
            {
            }
        };

        auto ValidItem(const ChoiceItem& item) -> bool
        {
            return ValidColor(item.swatch) && (!std::empty(item.text) || (item.swatch && !std::empty(item.name)));
        }

        auto Kind(const Control& value) -> std::optional<PaintKind>
        {
            constexpr auto paint = Overloaded{
                [](const Panel&) { return std::optional{PaintKind::Panel}; },
                [](const Label&) { return std::optional{PaintKind::Label}; },
                [](const Button&) { return std::optional{PaintKind::Button}; },
                [](const Toggle&) { return std::optional{PaintKind::Toggle}; },
                [](const ChoiceGroup&) { return std::optional{PaintKind::ChoiceItem}; },
                [](const Group&) { return std::optional<PaintKind>{}; },
            };
            return std::visit(paint, value);
        }

        auto Initialize(Record& entry) -> std::expected<void, Error>
        {
            entry.kind = Kind(entry.data.value);
            std::visit(
                [&](const auto& item)
                {
                    if constexpr (requires { item.name; })
                    {
                        entry.data.name = item.name;
                    }

                    if constexpr (requires { item.layout; })
                    {
                        entry.data.layout = item.layout;
                    }
                },
                entry.data.value);

            if (entry.data.layout && !Valid(*entry.data.layout))
            {
                return Invalid("add", "requires a valid layout");
            }

            const auto* choices = entry.choices();

            if (choices != nullptr)
            {
                if (std::empty(choices->name) || std::empty(choices->items) || (choices->selected && *choices->selected >= std::size(choices->items))
                    || (choices->mode != ChoiceMode::Radio && choices->mode != ChoiceMode::Buttons)
                    || !std::ranges::all_of(choices->items, ValidItem))
                {
                    return Invalid("add", "requires a named selector with valid items and selection");
                }

                entry.data.itemPalettes.resize(std::size(choices->items));
            }
            else if (entry.interactive() && std::empty(entry.name({})))
            {
                return Invalid("add", "requires a caption or accessible name");
            }

            return {};
        }

        auto PrepareParts(Record& entry, const Caption& prototype) -> std::expected<void, Error>
        {
            if (!entry.kind)
            {
                return {};
            }

            const auto* choices = entry.choices();
            entry.parts.resize(choices != nullptr ? std::size(choices->items) : 1);

            for (auto&& [i, leaf] : std::views::zip(std::views::iota(0UZ), entry.parts))
            {
                leaf.target.id = entry.id;

                if (choices != nullptr)
                {
                    leaf.target.item = i;
                }

                leaf.caption = prototype;
                const auto text = entry.text(leaf.target);
                auto metrics = prototype.text.measure(std::empty(text) ? std::string_view{" "} : text);

                if (!metrics)
                {
                    return std::unexpected{std::move(metrics.error())};
                }

                leaf.metrics = *metrics;

                if (std::empty(text))
                {
                    leaf.metrics.width = 0;
                }
            }

            return {};
        }

        auto RemoveNode(scene::Scene& scene, scene::NodeId id) -> void
        {
            if (scene.contains(id))
            {
                std::ignore = scene.remove(id);
            }
        }
    }

    auto Invalid(std::string_view operation, std::string_view reason) -> std::unexpected<Error>
    {
        return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = std::format("Controls::{} {}", operation, reason)}};
    }

    auto Registry::checking(std::string_view operation) const -> std::expected<void, Error>
    {
        if (callback || updates != 0)
        {
            return Invalid(operation, "cannot publish changes during a callback or update");
        }

        return {};
    }

    auto Registry::check(Target target, std::string_view operation, bool edit) const -> std::expected<void, Error>
    {
        if (edit && callback)
        {
            return Invalid(operation, "cannot edit controls during a callback");
        }

        if (!contains(target.id))
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidControlId,
                                         .message = std::format("Controls::{} requires a live control ID from this registry", operation)}};
        }

        const auto* group = at(target.id).choices();

        if (target.item && (group == nullptr || *target.item >= std::size(group->items)))
        {
            return Invalid(operation, "requires a valid choice item");
        }

        return {};
    }

    auto Registry::host(scene::NodeId node, std::optional<ControlId> child) const -> std::expected<void, Error>
    {
        auto info = scene.node(node);

        if (!info)
        {
            return std::unexpected{std::move(info.error())};
        }

        if (!info->isGroup)
        {
            return Invalid("attach", "requires a scene group");
        }

        // A physically detached descendant still depends on its UI parent for lifetime.
        while (child)
        {
            const auto content = contents.find(node);

            if (content != std::end(contents) && under(content->second, *child))
            {
                return Invalid("attach", "would create a cycle through a content node");
            }

            if (!info->parent)
            {
                break;
            }

            node = *info->parent;
            info = scene.node(node);

            if (!info)
            {
                return std::unexpected{std::move(info.error())};
            }
        }

        return {};
    }

    Registry::Registry(scene::Scene & owner, const Font* font) : scene{owner}, verified{detail::SceneQueries::membership(owner)}
    {
        if (font != nullptr)
        {
            prototype.text = Text{*font};
            prototype.baseSize = defaultSize = font->size();
        }

        if (const auto measured = prototype.text.measure("..."))
        {
            dots = *measured;
        }

        auto& entry = records.emplace_back();
        entry.id.generation_ = NextGeneration();
        entry.style.fontSize = defaultSize;
        themeWork.reserve(1);
    }

    Registry::~Registry()
    {
        for (const auto& record : records)
        {
            RemoveNode(scene, record.branch);
        }
    }

    auto Registry::ensureRoot() -> std::expected<void, Error>
    {
        auto& entry = records.front();

        if (!scene.contains(entry.branch))
        {
            // A moved-away scene can later return with its old version. Replacing
            // the root changes what the registry owns, even if insertion fails.
            if (verified != detail::SceneQueries::membership(scene))
            {
                verified.reset();
            }

            auto branch = scene.addGroup(scene.root());

            if (!branch)
            {
                return std::unexpected{std::move(branch.error())};
            }

            if (entry.content)
            {
                contents.erase(*entry.content);
                entry.content.reset();
            }

            entry.branch = entry.body = *branch;
            // Scene groups start visible. The first placement must hide even an empty root.
            entry.placed = true;
            entry.needsPlacement = entry.needsArrange = pending = true;
            scale = 0;
        }

        return {};
    }

    auto Registry::live(const Record& record) const -> bool
    {
        return scene.contains(record.branch) && scene.contains(record.body) && (!record.data.sceneParent || scene.contains(*record.data.sceneParent))
               && (!record.content || scene.contains(*record.content))
               && std::ranges::all_of(record.parts, [&](const Part& leaf) { return scene.contains(leaf.drawing) && scene.contains(leaf.hit); });
    }

    // A successful addition or reparent preserves existing attachments. Never vouch for
    // an earlier external change or a partial edit that still needs to be checked.
    auto Registry::acceptMembership(detail::SceneVersion prior) noexcept -> void
    {
        if (verified == prior)
        {
            verified = detail::SceneQueries::membership(scene);
        }
        else
        {
            verified.reset();
        }
    }

    auto Registry::contains(ControlId id) const -> bool
    {
        if (id.slot_ >= std::size(records) || id.generation_ == 0 || at(id).id != id)
        {
            return false;
        }

        if (verified == detail::SceneQueries::membership(scene))
        {
            return true;
        }

        // Until the next placement check, an attached descendant can outlive
        // its UI ancestor in the scene. Validate the full path on demand.
        while (id != root())
        {
            const auto& entry = at(id);

            if (!entry.data.parent || !live(entry))
            {
                return false;
            }

            id = *entry.data.parent;
        }

        return true;
    }

    auto Registry::descendants(ControlId id) const -> std::vector<ControlId>
    {
        std::vector<ControlId> result;
        std::vector pendingIds{id};

        while (!std::empty(pendingIds))
        {
            const auto next = pendingIds.back();
            pendingIds.pop_back();
            result.push_back(next);
            const auto& children = at(next).children;
            pendingIds.insert(std::end(pendingIds), std::rbegin(children), std::rend(children));
        }

        return result;
    }

    auto Registry::under(ControlId child, ControlId parent, bool ordinary) const -> bool
    {
        while (child != parent)
        {
            const auto& entry = at(child);

            if (!entry.data.parent || (ordinary && entry.data.sceneParent))
            {
                return false;
            }

            child = *entry.data.parent;
        }

        return true;
    }

    auto Registry::reorder() -> void
    {
        if (structure)
        {
            order = descendants(root());
            structure = false;
        }
    }

    auto Registry::eraseOrphans() -> void
    {
        for (auto id : order)
        {
            if (id != root() && at(id).id == id && !live(at(id)))
            {
                erase(id);
            }
        }
    }

    auto Registry::prune() -> void
    {
        reorder();
        auto current = detail::SceneQueries::membership(scene);

        while (current != verified)
        {
            eraseOrphans();
            reorder();
            verified = current;
            // Erasing one UI subtree can also remove the host of an earlier sibling.
            current = detail::SceneQueries::membership(scene);
        }
    }

    auto Registry::erase(ControlId id) -> void
    {
        const auto parent = *at(id).data.parent;
        const auto subtree = descendants(id);
        free.reserve(std::size(free) + std::size(subtree));
        hoverCache.reset();
        verified.reset();
        const auto affected = [&](const std::optional<Target>& target) { return target && under(target->id, id); };

        if (cursor || gap)
        {
            const auto entries = stops();
            const auto prior =
                cursor ? static_cast<std::size_t>(std::ranges::find_if(entries, [&](Target stop)
                                                                       { return stop.id == cursor->id && (!stop.item || stop.item == cursor->item); })
                                                  - std::begin(entries))
                       : std::min(*gap, std::size(entries));

            if (!cursor || affected(cursor))
            {
                gap = static_cast<std::size_t>(std::ranges::count_if(std::span{entries}.first(prior), [&](Target t) { return !under(t.id, id); }));
                cursor.reset();
            }
        }

        if (affected(input.pressed))
        {
            cancelPress();
        }

        for (auto* target : {&input.hovered, &input.focused, &saved, &selectionFocus})
        {
            if (affected(*target))
            {
                target->reset();
            }
        }

        std::erase_if(explicitOrder, [&](auto entry) { return under(entry, id); });
        std::erase(at(parent).children, id);

        for (const auto child : subtree)
        {
            auto& record = at(child);
            RemoveNode(scene, record.branch);

            if (record.content)
            {
                contents.erase(*record.content);
            }

            for (const auto& leaf : record.parts)
            {
                hits.erase(leaf.hit);
                drawings.erase(leaf.drawing);
            }

            record = {};
            free.push_back(child.slot_);
        }

        structure = true;
        dirty(parent);
    }

    auto Registry::attachNodes(Record & entry, scene::NodeId parent) -> std::expected<void, Error>
    {
        auto group = scene.addGroup(parent);

        if (!group)
        {
            return std::unexpected{std::move(group.error())};
        }

        entry.branch = *group;

        for (auto& leaf : entry.parts)
        {
            auto hit = scene.add(*group, Empty{});

            if (!hit)
            {
                return std::unexpected{std::move(hit.error())};
            }

            leaf.hit = *hit;

            if (auto shader = scene.setShader(*hit, ShaderBinding{}); !shader)
            {
                return shader;
            }

            if (auto blend = scene.setBlend(*hit, BlendMode::Alpha); !blend)
            {
                return blend;
            }

            auto drawing = scene.add(*group, Empty{});

            if (!drawing)
            {
                return std::unexpected{std::move(drawing.error())};
            }

            leaf.drawing = *drawing;
            hits.emplace(*hit, leaf.target);
            drawings.insert(*drawing);
        }

        auto body = scene.addGroup(*group);

        if (!body)
        {
            return std::unexpected{std::move(body.error())};
        }

        entry.body = *body;
        return scene.setVisible(*group, false);
    }

    auto Registry::add(ControlId parent, std::optional<scene::NodeId> node, Control value) -> std::expected<ControlId, Error>
    {
        if (auto valid = check(parent, "add"); !valid)
        {
            return std::unexpected{std::move(valid.error())};
        }

        if (node)
        {
            if (auto valid = host(*node); !valid)
            {
                return std::unexpected{std::move(valid.error())};
            }
        }

        Record entry;
        entry.data.value = std::move(value);
        entry.data.parent = parent;
        entry.data.sceneParent = node;

        if (auto valid = Initialize(entry); !valid)
        {
            return std::unexpected{std::move(valid.error())};
        }

        const bool fresh = std::empty(free);
        entry.id.slot_ = fresh ? std::size(records) : free.back();
        entry.id.generation_ = NextGeneration();
        const auto id = entry.id;

        if (auto ready = PrepareParts(entry, prototype); !ready)
        {
            return std::unexpected{std::move(ready.error())};
        }

        // Reserve traversal space before publishing a new ID. Subsequent changes to
        // a theme or parent can then propagate without allocating midway.
        if (fresh && std::size(records) == themeWork.capacity())
        {
            themeWork.reserve(2 * std::size(records));
        }

        inherit(entry, themeWork);
        const auto prior = detail::SceneQueries::membership(scene);

        if (std::size(records) == 1)
        {
            verified = prior;
        }

        const bool newRoot = !scene.contains(records.front().branch);

        if (auto ready = ensureRoot(); !ready)
        {
            return std::unexpected{std::move(ready.error())};
        }

        const auto cleanup = [&]
        {
            for (const auto& leaf : entry.parts)
            {
                hits.erase(leaf.hit);
                drawings.erase(leaf.drawing);
            }

            RemoveNode(scene, entry.branch);

            if (newRoot)
            {
                RemoveNode(scene, records.front().branch);
            }
        };

        try
        {
            if (auto created = attachNodes(entry, node.value_or(at(parent).body)); !created)
            {
                cleanup();
                return std::unexpected{std::move(created.error())};
            }

            if (fresh)
            {
                records.emplace_back();
            }

            at(parent).children.push_back(id);
        }
        catch (...)
        {
            if (fresh && id.slot_ < std::size(records))
            {
                records.pop_back();
            }

            cleanup();
            throw;
        }

        if (!fresh)
        {
            free.pop_back();
        }

        at(id) = std::move(entry);
        structure = true;
        dirty(id);
        acceptMembership(prior);
        return id;
    }

    Controls::Controls(scene::Scene & scene) : state_{std::make_unique<Registry>(scene, nullptr)}
    {
    }

    Controls::Controls(scene::Scene & scene, const Font& font) : state_{std::make_unique<Registry>(scene, &font)}
    {
    }

    Controls::~Controls() = default;

    auto Controls::beginUpdate() -> std::expected<void, Error>
    {
        if (state_->callback)
        {
            return Invalid("update", "cannot run inside a callback");
        }

        ++state_->updates;
        return {};
    }

    auto Controls::endUpdate() noexcept -> void
    {
        --state_->updates;
    }

    auto Controls::root() const -> ControlId
    {
        return state_->root();
    }

    auto Controls::contains(ControlId id) const -> bool
    {
        return state_->contains(id);
    }

    auto Controls::add(ControlId parent, Control value) -> std::expected<ControlId, Error>
    {
        return state_->add(parent, {}, std::move(value));
    }

    auto Controls::add(scene::NodeId parent, Control value) -> std::expected<ControlId, Error>
    {
        return state_->add(root(), parent, std::move(value));
    }

    auto Controls::info(ControlId id) const -> std::expected<ControlInfo, Error>
    {
        if (auto valid = state_->check(id, "info", false); !valid)
        {
            return std::unexpected{std::move(valid.error())};
        }

        return state_->at(id).data;
    }

    auto Controls::children(ControlId id) const -> std::expected<std::vector<ControlId>, Error>
    {
        if (auto valid = state_->check(id, "children", false); !valid)
        {
            return std::unexpected{std::move(valid.error())};
        }

        auto result = state_->at(id).children;
        std::erase_if(result, [&](auto child) { return !contains(child); });
        return result;
    }

    auto Controls::remove(ControlId id) -> std::expected<void, Error>
    {
        if (auto valid = state_->check(id, "remove"); !valid)
        {
            return valid;
        }

        if (id == root())
        {
            return Invalid("remove", "cannot remove the root");
        }

        state_->erase(id);
        return {};
    }

    auto Controls::contentNode(ControlId id) -> std::expected<scene::NodeId, Error>
    {
        auto& s = *state_;

        if (auto valid = s.check(id, "contentNode"); !valid)
        {
            return std::unexpected{std::move(valid.error())};
        }

        const auto prior = detail::SceneQueries::membership(s.scene);

        if (auto ready = s.ensureRoot(); !ready)
        {
            return std::unexpected{std::move(ready.error())};
        }

        auto& entry = s.at(id);

        if (entry.content)
        {
            if (s.scene.contains(*entry.content))
            {
                return *entry.content;
            }

            s.contents.erase(*entry.content);
            entry.content.reset();
        }

        auto node = s.scene.addGroup(entry.body);

        if (!node)
        {
            return std::unexpected{std::move(node.error())};
        }

        for (auto child : entry.children)
        {
            if (!s.at(child).data.sceneParent && contains(child))
            {
                if (auto ordered = s.scene.moveBefore(*node, s.at(child).branch); !ordered)
                {
                    RemoveNode(s.scene, *node);
                    return std::unexpected{std::move(ordered.error())};
                }

                break;
            }
        }

        try
        {
            s.contents.emplace(*node, id);
        }
        catch (...)
        {
            RemoveNode(s.scene, *node);
            throw;
        }

        entry.content = *node;
        s.acceptMembership(prior);
        return node;
    }

    auto Controls::attach(ControlId id, std::optional<scene::NodeId> host) -> std::expected<void, Error>
    {
        auto& s = *state_;

        if (auto valid = s.check(id, "attach"); !valid)
        {
            return valid;
        }

        auto& entry = s.at(id);

        if (!entry.data.parent)
        {
            return Invalid("attach", "cannot attach the root");
        }

        if (entry.data.sceneParent == host)
        {
            return {};
        }

        if (host)
        {
            if (auto valid = s.host(*host, id); !valid)
            {
                return valid;
            }
        }

        const auto& parent = s.at(*entry.data.parent);
        const auto prior = detail::SceneQueries::membership(s.scene);

        if (auto changed = s.scene.reparent(entry.branch, host.value_or(parent.body)); !changed)
        {
            return changed;
        }

        if (!entry.data.sceneParent)
        {
            entry.detachedBox = entry.data.manualBounds;
        }

        entry.data.manualBounds = host ? std::nullopt : entry.detachedBox;
        entry.data.sceneParent = host;

        if (!host)
        {
            const auto after = std::next(std::ranges::find(parent.children, id));

            for (auto next : std::ranges::subrange(after, std::end(parent.children)))
            {
                if (!s.at(next).data.sceneParent && contains(next))
                {
                    if (auto moved = s.scene.moveBefore(entry.branch, s.at(next).branch); !moved)
                    {
                        return moved;
                    }

                    break;
                }
            }
        }

        s.dirty(parent.id);
        s.dirty(id);
        s.acceptMembership(prior);
        return {};
    }

    auto Controls::move(ControlId id, ControlId parent, std::optional<ControlId> before) -> std::expected<void, Error>
    {
        auto& s = *state_;

        for (auto target : {id, parent, before.value_or(parent)})
        {
            if (auto valid = s.check(target, "move"); !valid)
            {
                return valid;
            }
        }

        auto& entry = s.at(id);

        if (!entry.data.parent || s.under(parent, id) || (before && s.at(*before).data.parent != parent))
        {
            return Invalid("move", "requires an acyclic move before a direct child of the destination");
        }

        if (before == id)
        {
            return {};
        }

        const auto old = *entry.data.parent;
        auto& destination = s.at(parent);
        auto children = destination.children;
        std::erase(children, id);
        const auto pos = before ? std::ranges::find(children, *before) : std::end(children);
        const auto host = old == parent ? entry.data.sceneParent : std::nullopt;
        std::optional<scene::NodeId> next;

        for (auto sibling : std::ranges::subrange(pos, std::end(children)))
        {
            if (s.at(sibling).data.sceneParent == host && contains(sibling))
            {
                next = s.at(sibling).branch;
                break;
            }
        }

        children.insert(pos, id);
        const auto prior = detail::SceneQueries::membership(s.scene);

        if (old != parent)
        {
            // A detached descendant may own an ancestor of the destination in the scene.
            if (auto valid = s.host(destination.body, id); !valid)
            {
                return valid;
            }

            if (auto changed = s.scene.reparent(entry.branch, destination.body); !changed)
            {
                return changed;
            }

            if (entry.data.sceneParent)
            {
                entry.data.sceneParent.reset();
                entry.data.manualBounds = entry.detachedBox;
            }

            std::erase(s.at(old).children, id);
        }

        if (auto moved = s.scene.moveBefore(entry.branch, next); !moved)
        {
            return moved;
        }

        destination.children = std::move(children);
        entry.data.parent = parent;
        s.structure = true;
        s.dirty(old);
        s.dirty(id);
        s.resolve(id);
        s.acceptMembership(prior);
        s.cancelUnavailable();
        return {};
    }
}
