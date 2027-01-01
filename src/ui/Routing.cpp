module fungl.ui;

import std;
import fungl;
import fungl.scene;
import :registry;

extern "C++" namespace fungl::ui
{
    namespace
    {
        using Key = EventKeyboard::Key;
        using Kind = Sequence::Kind;

        auto Actionable(Registry& state, Target target, std::string_view operation) -> std::expected<void, Error>
        {
            if (auto result = state.check(target, operation); !result)
            {
                return result;
            }

            const auto& record = state.at(target.id);

            if (!record.interactive() || (record.choices() != nullptr && !target.item))
            {
                return Invalid(operation, "requires a button, toggle or choice item");
            }

            return {};
        }

        auto Blocked(Registry& registry, std::string_view method) -> bool
        {
            if (registry.callback)
            {
                registry.callbackError = Invalid(method, "cannot run inside a callback").error();
                return true;
            }

            return false;
        }
    }

    auto Reply::activated() const noexcept -> std::optional<ControlId>
    {
        if (action)
        {
            if (const auto* command = std::get_if<Activated>(&*action))
            {
                return command->id;
            }
        }

        return {};
    }

    auto Reply::activated(ControlId id) const noexcept -> bool
    {
        return activated() == id;
    }

    auto Reply::toggled(ControlId id) const noexcept -> std::optional<bool>
    {
        if (action)
        {
            if (const auto* toggle = std::get_if<Toggled>(&*action); toggle != nullptr && toggle->id == id)
            {
                return toggle->checked;
            }
        }

        return {};
    }

    auto Reply::chosen(ControlId id) const noexcept -> std::optional<std::size_t>
    {
        if (action)
        {
            if (const auto* choice = std::get_if<Chosen>(&*action); choice != nullptr && choice->id == id)
            {
                return choice->selected;
            }
        }

        return {};
    }

    auto Registry::perform(Target target) -> Reply
    {
        auto& value = at(target.id).data.value;
        Reply reply{.handled = true};

        if (auto* toggle = std::get_if<Toggle>(&value))
        {
            toggle->checked = !toggle->checked;
            paintPending = true;
            reply.action = Toggled{.id = target.id, .checked = toggle->checked};
        }
        else if (auto* choices = std::get_if<ChoiceGroup>(&value); choices != nullptr && target.item)
        {
            reply.action = Chosen{.id = target.id, .previous = choices->selected, .selected = *target.item};

            if (choices->selected != target.item)
            {
                choices->selected = target.item;
                paintPending = true;
            }
        }
        else if (std::holds_alternative<Button>(value))
        {
            reply.action = Activated{target.id};
        }

        return reply;
    }

    auto Registry::cancelPress() -> void
    {
        if (active && active->kind == Kind::Touch)
        {
            input.hovered.reset();
        }

        input.pressed.reset();
        input.armed = false;
        active.reset();
    }

    auto Registry::forgetFocus() -> void
    {
        input.focused.reset();
        saved.reset();
        restoring = false;
        cursor.reset();
        gap.reset();
        selectionFocus.reset();
    }

    auto Registry::cancelUnavailable() -> void
    {
        const auto unavailable = [&](Target target) { return !contains(target.id) || !at(target.id).flags(target).empty() || blocked(target.id); };

        if (input.pressed && unavailable(*input.pressed))
        {
            cancelPress();
        }

        if (input.focused && unavailable(*input.focused))
        {
            input.focused.reset();
        }
    }

    auto Controls::cancel() -> void
    {
        if (!Blocked(*state_, "cancel"))
        {
            state_->cancelPress();
            state_->forgetFocus();
        }
    }

    auto Controls::interaction() const -> Interaction
    {
        return state_->input;
    }

    InputSuspension::InputSuspension(InputSuspension && other) noexcept : count_{std::exchange(other.count_, nullptr)}
    {
    }

    InputSuspension::~InputSuspension() noexcept
    {
        if (count_ != nullptr)
        {
            --*count_;
        }
    }

    auto Controls::suspend() -> InputSuspension
    {
        if (Blocked(*state_, "suspend"))
        {
            return InputSuspension{nullptr};
        }

        if (state_->suspensions++ == 0)
        {
            state_->cancelPress();
            state_->input.hovered.reset();
            state_->mouse.reset();
            state_->owned.clear();
        }

        return InputSuspension{&state_->suspensions};
    }

    auto Controls::setTabPolicy(TabPolicy policy) -> void
    {
        if (!Blocked(*state_, "setTabPolicy"))
        {
            state_->policy = policy;
        }
    }

    auto Controls::setTabOrder(std::span<const ControlId> order) -> std::expected<void, Error>
    {
        if (state_->callback)
        {
            return Invalid("setTabOrder", "cannot run inside a callback");
        }

        std::unordered_set<ControlId> seen;

        for (auto id : order)
        {
            if (auto valid = state_->check(id, "setTabOrder"); !valid)
            {
                return valid;
            }

            if (!state_->at(id).interactive() || !seen.insert(id).second)
            {
                return Invalid("setTabOrder", "requires distinct interactive controls");
            }
        }

        state_->explicitOrder.assign(std::begin(order), std::end(order));
        return {};
    }

    auto Controls::tabOrder() const -> std::vector<ControlId>
    {
        return state_->explicitOrder;
    }

    auto Registry::stops() const -> std::vector<Target>
    {
        std::vector<Target> result;
        const auto append = [&](ControlId id)
        {
            const auto& record = at(id);

            if (!record.interactive())
            {
                return;
            }

            if (const auto* group = record.choices(); group != nullptr && group->mode == ChoiceMode::Buttons)
            {
                for (const auto& leaf : record.parts)
                {
                    result.push_back(leaf.target);
                }
            }
            else
            {
                result.emplace_back(id);
            }
        };

        for (auto id : explicitOrder)
        {
            append(id);
        }

        const auto visit = [&](const auto& entries)
        {
            for (auto id : entries)
            {
                if (!std::ranges::contains(explicitOrder, id))
                {
                    append(id);
                }
            }
        };

        if (structure)
        {
            visit(descendants(root()));
        }
        else
        {
            visit(order);
        }

        return result;
    }

    namespace
    {
        auto TabOffset(const Registry& registry, std::span<const Target> entries, bool backward) -> std::size_t
        {
            if (const auto cursor = registry.cursor)
            {
                const auto it = std::ranges::find_if(entries, [&](Target t) { return t.id == cursor->id && (!t.item || t.item == cursor->item); });

                if (it != std::end(entries))
                {
                    return static_cast<std::size_t>(it - std::begin(entries)) + (backward ? 0 : 1);
                }
            }

            return registry.gap.value_or(backward ? std::size(entries) : 0);
        }

        // A radio group occupies one stop. Enter it at the selection, or the first available item.
        auto TabTarget(Registry& registry, Target stop, const View& view) -> std::expected<std::optional<Target>, Error>
        {
            const auto& entry = registry.at(stop.id);
            const auto* group = entry.choices();

            if (group == nullptr || stop.item)
            {
                return registry.eligible(stop, view).transform([&](bool allowed) { return allowed ? std::optional{stop} : std::nullopt; });
            }

            if (group->selected)
            {
                const Target selected{.id = stop.id, .item = group->selected};
                auto allowed = registry.eligible(selected, view);

                if (!allowed)
                {
                    return std::unexpected{std::move(allowed.error())};
                }

                if (*allowed)
                {
                    return selected;
                }
            }

            for (const auto& leaf : entry.parts)
            {
                auto allowed = registry.eligible(leaf.target, view);

                if (!allowed)
                {
                    return std::unexpected{std::move(allowed.error())};
                }

                if (*allowed)
                {
                    return leaf.target;
                }
            }

            return std::nullopt;
        }
    }

    auto Registry::tab(bool backward, const View& view) -> std::expected<Reply, Error>
    {
        const auto entries = stops();
        const auto count = std::size(entries);
        auto offset = TabOffset(*this, entries, backward);

        for (std::size_t step = 0; step < count; ++step)
        {
            if ((backward && offset == 0) || (!backward && offset >= count))
            {
                if (policy == TabPolicy::Leave)
                {
                    break;
                }

                offset = backward ? count : 0;
            }

            const auto stop = entries[backward ? --offset : offset++];
            auto target = TabTarget(*this, stop, view);

            if (!target)
            {
                return std::unexpected{std::move(target.error())};
            }

            if (*target)
            {
                cursor = input.focused = *target;
                gap.reset();
                saved.reset();
                return Reply{.handled = true};
            }
        }

        if (policy == TabPolicy::Leave)
        {
            forgetFocus();
            return Reply{.tabExit = backward ? TabExit::Backward : TabExit::Forward};
        }

        return Reply{};
    }

    auto Registry::arrow(Key code, const View& view) -> std::expected<Reply, Error>
    {
        if (!input.focused)
        {
            return Reply{};
        }

        const auto current = *input.focused;
        const auto& entry = at(current.id);

        if (const auto* group = entry.choices(); group == nullptr || group->mode != ChoiceMode::Radio)
        {
            return Reply{};
        }

        const auto box = part(current).box;
        std::vector<Target> all;
        std::vector<Target> column;
        bool singleRow = true;

        for (const auto& leaf : entry.parts)
        {
            auto allowed = eligible(leaf.target, view);

            if (!allowed)
            {
                return std::unexpected{std::move(allowed.error())};
            }

            if (*allowed)
            {
                all.push_back(leaf.target);
                singleRow &= leaf.box.top == box.top;

                if (leaf.box.left == box.left)
                {
                    column.push_back(leaf.target);
                }
            }
        }

        const auto& sequence = singleRow || code == Key::Right || code == Key::Left ? all : column;
        const auto it = std::ranges::find(sequence, current);

        if (it == std::end(sequence))
        {
            return Reply{.handled = true};
        }

        const auto count = std::size(sequence);
        const auto step = code == Key::Left || code == Key::Up ? count - 1 : 1;
        const auto next = sequence[(static_cast<std::size_t>(it - std::begin(sequence)) + step) % count];
        input.focused = cursor = next;
        return perform(next);
    }

    auto Registry::key(const EventKeyboard& event, const View& view) -> std::expected<Reply, Error>
    {
        const auto code = event.key;
        const Sequence sequence{.kind = Kind::Key, .device = event.device, .code = std::to_underlying(code)};

        if (event.type == EventKeyboard::Type::Released)
        {
            const bool handled = std::erase(owned, sequence) > 0;

            if (active == sequence && input.pressed)
            {
                const auto target = *input.pressed;
                cancelPress();
                return perform(target);
            }

            return Reply{.handled = handled};
        }

        if (event.repeat)
        {
            return Reply{.handled = std::ranges::contains(owned, sequence)};
        }

        std::erase(owned, sequence);
        using Mod = EventKeyboard::Modifiers;
        const auto modified = event.modifiers.test({Mod::Control, Mod::Alt, Mod::AltGr, Mod::Super}, FlagMatch::Any);
        const bool activation = code == Key::Space || code == Key::Enter || code == Key::NumpadEnter;
        std::expected<Reply, Error> result = Reply{};

        if (!modified && code == Key::Escape && (active || input.focused))
        {
            forgetFocus();
            cancelPress();
            result->handled = true;
        }
        else if (active)
        {
            result->handled = true;
        }
        else if (!modified && code == Key::Tab)
        {
            result = tab(event.modifiers.test(Mod::Shift), view);
        }
        else if (!modified && input.focused && activation)
        {
            active = sequence;
            input.pressed = input.focused;
            input.armed = result->handled = true;
        }
        else if (!modified && input.focused && (code == Key::Left || code == Key::Right || code == Key::Up || code == Key::Down))
        {
            result = arrow(code, view);
        }

        if (result && result->handled)
        {
            owned.push_back(sequence);
        }

        return result;
    }

    namespace
    {
        auto CapturedPoint(Registry& registry, Target target, const PickResult& front, Point position, bool release, const View& view) -> Reply
        {
            registry.pointer = position;
            registry.input.armed = front.control && front.control->target == target && front.control->enabled;
            const auto& leaf = registry.part(target);
            auto mapping = registry.scene.viewMapping(leaf.hit, view.mapping);
            auto inverse = mapping ? mapping->windowTransform(view.size).inverse() : std::nullopt;
            Reply reply{.handled = true};

            if (inverse && registry.contains(target.id))
            {
                const auto local = inverse->apply(position) - Point{.x = leaf.box.left, .y = leaf.box.top};

                if (release && registry.input.armed)
                {
                    reply = registry.perform(target);
                }

                reply.controlHit = ControlHit{.target = target, .local = local, .enabled = true};
            }

            if (release && registry.active)
            {
                std::erase(registry.owned, *registry.active);
                registry.cancelPress();
            }

            return reply;
        }

        auto BeginPress(Registry& registry, Sequence sequence, Point position, Reply& reply) -> void
        {
            std::erase(registry.owned, sequence);
            registry.input.focused.reset();
            registry.saved.reset();
            registry.restoring = false;

            if (!reply.controlHit)
            {
                return;
            }

            const auto target = reply.controlHit->target;
            reply.handled = true;
            registry.owned.push_back(sequence);

            if (registry.at(target.id).interactive())
            {
                registry.cursor = target;
                registry.gap.reset();
            }

            const bool touch = sequence.kind == Kind::Touch;

            if (touch && !reply.controlHit->enabled)
            {
                registry.input.hovered.reset();
            }

            if (reply.controlHit->enabled && (touch || sequence.code == std::to_underlying(EventMouse::Button::Left)))
            {
                registry.active = sequence;
                registry.pointer = position;
                registry.input.pressed = target;
                registry.input.armed = true;
            }
        }
    }

    auto Registry::point(Sequence sequence, Point position, bool press, bool release, const View& view) -> std::expected<Reply, Error>
    {
        const bool touch = sequence.kind == Kind::Touch;
        const bool motion = !press && !release;
        const bool captured = active == sequence || (motion && active && active->kind == Kind::Mouse && !touch && active->device == sequence.device);

        if (active && press)
        {
            if (!std::ranges::contains(owned, sequence))
            {
                owned.push_back(sequence);
            }

            return Reply{.handled = true};
        }

        if (!captured && (release || (motion && touch)))
        {
            const bool handled = release ? std::erase(owned, sequence) > 0 : std::ranges::contains(owned, sequence);
            return Reply{.handled = handled};
        }

        if (active && !captured && active->kind != Kind::Key)
        {
            return Reply{.handled = true};
        }

        auto front = pick(position, view);

        if (!front)
        {
            return std::unexpected{std::move(front.error())};
        }

        mouse = touch ? std::nullopt : std::optional{position};
        input.hovered = (!touch || !release) && front->control ? std::optional{front->control->target} : std::nullopt;

        if (captured && input.pressed)
        {
            return CapturedPoint(*this, *input.pressed, *front, position, release, view);
        }

        Reply reply{.controlHit = front->control, .hit = front->hit};

        if (press)
        {
            BeginPress(*this, sequence, position, reply);
        }

        return reply;
    }

    auto Registry::window(EventWindow::Type type) -> void
    {
        using enum EventWindow::Type;

        if (type == Focused || type == Resumed)
        {
            restoring = saved.has_value();
        }

        if (type == LostFocus || type == Backgrounding || type == Backgrounded || type == Closed || type == Hidden || type == Minimized
            || type == Resized)
        {
            cancelPress();
            mouse.reset();
            input.hovered.reset();

            if (type != Resized)
            {
                if (input.focused)
                {
                    saved = input.focused;
                }

                restoring = false;
                input.focused.reset();
                owned.clear();
            }
        }
    }

    namespace
    {
        auto RouteMouse(Registry& registry, const EventMouse& mouse, const View& view) -> std::expected<Reply, Error>
        {
            using enum EventMouse::Type;

            if (mouse.type == Left)
            {
                registry.mouse.reset();
                registry.input.hovered.reset();

                if (registry.active && registry.active->kind == Kind::Mouse)
                {
                    registry.input.armed = false;
                }

                return Reply{};
            }

            if (mouse.type == Entered)
            {
                return Reply{};
            }

            if (mouse.type == WheelScrolled)
            {
                if (registry.active)
                {
                    return Reply{.handled = true};
                }

                return registry.pick(mouse.position, view)
                    .transform([](const PickResult& front) { return Reply{.controlHit = front.control, .hit = front.hit}; });
            }

            const Sequence sequence{.kind = Kind::Mouse, .device = mouse.device, .code = std::to_underlying(mouse.button)};
            return registry.point(sequence, mouse.position, mouse.type == ButtonPressed, mouse.type == ButtonReleased, view);
        }
    }

    auto Registry::route(const Event& event, const View& view) -> std::expected<Reply, Error>
    {
        if (const auto* change = std::get_if<EventWindow>(&event))
        {
            window(change->type);
            return Reply{};
        }

        const auto* mouseEvent = std::get_if<EventMouse>(&event);
        const auto* touch = std::get_if<EventTouch>(&event);

        if ((mouseEvent != nullptr && mouseEvent->synthetic) || (touch != nullptr && touch->synthetic))
        {
            return Reply{.handled = true};
        }

        if (auto result = place(view); !result)
        {
            return std::unexpected{std::move(result.error())};
        }

        if (auto result = recheck(view, mouseEvent == nullptr && touch == nullptr); !result)
        {
            return std::unexpected{std::move(result.error())};
        }

        if (const auto* keyboard = std::get_if<EventKeyboard>(&event))
        {
            return key(*keyboard, view);
        }

        if (mouseEvent != nullptr)
        {
            return RouteMouse(*this, *mouseEvent, view);
        }

        if (touch != nullptr)
        {
            using enum EventTouch::Type;
            const Sequence sequence{.kind = Kind::Touch, .device = touch->device, .code = touch->finger};

            if (touch->type == Canceled)
            {
                if (active == sequence)
                {
                    cancelPress();
                }

                return Reply{.handled = std::erase(owned, sequence) > 0};
            }

            return point(sequence, touch->position, touch->type == Pressed, touch->type == Released, view);
        }

        return Reply{};
    }

    auto Controls::route(const Event& event, const View& view) -> std::expected<Reply, Error>
    {
        if (auto valid = state_->checking("route"); !valid)
        {
            return std::unexpected{std::move(valid.error())};
        }

        if (state_->suspensions != 0)
        {
            return Reply{};
        }

        auto result = state_->route(event, view);

        if (!result)
        {
            state_->cancelPress();
        }

        return result;
    }

    auto Controls::focus(Target target, const View& view) -> std::expected<bool, Error>
    {
        auto& s = *state_;

        if (auto valid = s.checking("focus"); !valid)
        {
            return std::unexpected{std::move(valid.error())};
        }

        if (s.suspensions != 0)
        {
            return false;
        }

        if (auto valid = Actionable(s, target, "focus"); !valid)
        {
            return std::unexpected{std::move(valid.error())};
        }

        s.saved.reset();
        s.restoring = false;

        if (auto result = layout(view); !result)
        {
            return std::unexpected{std::move(result.error())};
        }

        if (s.active)
        {
            return false;
        }

        auto allowed = s.eligible(target, view);

        if (allowed && *allowed)
        {
            s.input.focused = s.cursor = target;
            s.gap.reset();
        }

        return allowed;
    }

    auto Controls::activate(Target target, const View& view) -> std::expected<Reply, Error>
    {
        auto& s = *state_;

        if (auto valid = s.checking("activate"); !valid)
        {
            return std::unexpected{std::move(valid.error())};
        }

        if (s.suspensions != 0)
        {
            return Reply{};
        }

        if (auto valid = Actionable(s, target, "activate"); !valid)
        {
            return std::unexpected{std::move(valid.error())};
        }

        if (auto result = layout(view); !result)
        {
            return std::unexpected{std::move(result.error())};
        }

        if (s.active)
        {
            return Reply{};
        }

        return s.eligible(target, view).transform([&](bool allowed) { return allowed ? s.perform(target) : Reply{}; });
    }
}
