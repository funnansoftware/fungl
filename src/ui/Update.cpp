module fungl.ui;

import std;
import fungl;
import fungl.scene;

extern "C++" namespace fungl::ui
{
    Update::Update(Controls & controls, detail::UpdateScope & scope) : controls_{controls}, scope_{scope}
    {
        auto result = controls_.beginUpdate();

        if (!result)
        {
            scope_.reject(std::move(result.error()));
            return;
        }

        active_ = true;
    }

    Update::~Update() noexcept
    {
        if (active_)
        {
            controls_.endUpdate();
        }
    }

    auto Update::add(ControlId parent, Control value, std::source_location where) -> ControlId
    {
        return scope_.apply(where, [&] { return controls_.add(parent, std::move(value)); });
    }

    auto Update::add(scene::NodeId parent, Control value, std::source_location where) -> ControlId
    {
        return scope_.apply(where, [&] { return controls_.add(parent, std::move(value)); });
    }

    auto Update::contentNode(ControlId id, std::source_location where) -> scene::NodeId
    {
        return scope_.apply(where, [&] { return controls_.contentNode(id); });
    }

    auto Update::attach(ControlId id, std::optional<scene::NodeId> host, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return controls_.attach(id, host); });
    }

    auto Update::move(ControlId id, ControlId parent, std::optional<ControlId> before, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return controls_.move(id, parent, before); });
    }

    auto Update::remove(ControlId id, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return controls_.remove(id); });
    }

    auto Update::setName(Target target, std::string_view name, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return controls_.setName(target, name); });
    }

    auto Update::setEnabled(Target target, bool enabled, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return controls_.setEnabled(target, enabled); });
    }

    auto Update::setVisible(Target target, bool visible, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return controls_.setVisible(target, visible); });
    }

    auto Update::setText(Target target, std::string_view text, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return controls_.setText(target, text); });
    }

    auto Update::setChecked(ControlId id, bool checked, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return controls_.setChecked(id, checked); });
    }

    auto Update::setSelected(ControlId id, std::optional<std::size_t> index, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return controls_.setSelected(id, index); });
    }

    auto Update::setItem(ControlId id, std::size_t index, ChoiceItem item, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return controls_.setItem(id, index, std::move(item)); });
    }

    auto Update::setStyle(ControlId id, Style style, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return controls_.setStyle(id, style); });
    }

    auto Update::setStyle(ControlId id, PaintKind kind, Style style, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return controls_.setStyle(id, kind, style); });
    }

    auto Update::setPalette(Target target, Palette palette, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return controls_.setPalette(target, palette); });
    }

    auto Update::setPalette(ControlId id, PaintKind kind, Palette palette, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return controls_.setPalette(id, kind, palette); });
    }

    auto Update::setPainter(ControlId id, ControlPainter painter, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return controls_.setPainter(id, std::move(painter)); });
    }

    auto Update::invalidate(ControlId id, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return controls_.invalidate(id); });
    }

    auto Update::setLayout(ControlId id, std::optional<Layout> layout, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return controls_.setLayout(id, layout); });
    }

    auto Update::setItemLayout(ControlId id, std::optional<Layout> layout, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return controls_.setItemLayout(id, layout); });
    }

    auto Update::setSizePolicy(ControlId id, SizePolicy policy, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return controls_.setSizePolicy(id, policy); });
    }

    auto Update::arrange(ControlId id, Bounds box, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return controls_.arrange(id, box); });
    }

    auto Update::setHitTest(std::function<bool(scene::NodeId, Point)> accepts, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return controls_.setHitTest(std::move(accepts)); });
    }

    auto Update::setTabOrder(std::span<const ControlId> order, std::source_location where) -> void
    {
        scope_.apply(where, [&] { return controls_.setTabOrder(order); });
    }
}
