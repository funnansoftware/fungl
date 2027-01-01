export module fungl.ui:update;

import std;
import fungl;
import fungl.scene;
import :controls;

export extern "C++" namespace fungl::ui
{
    class Update
    {
    public:
        Update(const Update&) = delete;
        Update(Update&&) = delete;
        auto operator=(const Update&) -> Update& = delete;
        auto operator=(Update&&) -> Update& = delete;
        ~Update() noexcept;

        [[nodiscard]] auto failed() const noexcept -> bool
        {
            return scope_.failed();
        }

        [[nodiscard]] auto add(ControlId parent, Control value, std::source_location where = std::source_location::current()) -> ControlId;
        [[nodiscard]] auto add(scene::NodeId parent, Control value, std::source_location where = std::source_location::current()) -> ControlId;
        [[nodiscard]] auto contentNode(ControlId id, std::source_location where = std::source_location::current()) -> scene::NodeId;
        auto attach(ControlId id, std::optional<scene::NodeId> host, std::source_location where = std::source_location::current()) -> void;
        auto move(ControlId id, ControlId parent, std::optional<ControlId> before = {}, std::source_location where = std::source_location::current())
            -> void;
        auto remove(ControlId id, std::source_location where = std::source_location::current()) -> void;
        auto setName(Target target, std::string_view name, std::source_location where = std::source_location::current()) -> void;
        auto setEnabled(Target target, bool enabled, std::source_location where = std::source_location::current()) -> void;
        auto setVisible(Target target, bool visible, std::source_location where = std::source_location::current()) -> void;
        auto setText(Target target, std::string_view text, std::source_location where = std::source_location::current()) -> void;
        auto setChecked(ControlId id, bool checked, std::source_location where = std::source_location::current()) -> void;
        auto setSelected(ControlId id, std::optional<std::size_t> index, std::source_location where = std::source_location::current()) -> void;
        auto setItem(ControlId id, std::size_t index, ChoiceItem item, std::source_location where = std::source_location::current()) -> void;
        auto setStyle(ControlId id, Style style, std::source_location where = std::source_location::current()) -> void;
        auto setStyle(ControlId id, PaintKind kind, Style style, std::source_location where = std::source_location::current()) -> void;
        auto setPalette(Target target, Palette palette, std::source_location where = std::source_location::current()) -> void;
        auto setPalette(ControlId id, PaintKind kind, Palette palette, std::source_location where = std::source_location::current()) -> void;
        auto setPainter(ControlId id, ControlPainter painter, std::source_location where = std::source_location::current()) -> void;
        auto invalidate(ControlId id, std::source_location where = std::source_location::current()) -> void;
        auto setLayout(ControlId id, std::optional<Layout> layout, std::source_location where = std::source_location::current()) -> void;
        auto setItemLayout(ControlId id, std::optional<Layout> layout, std::source_location where = std::source_location::current()) -> void;
        auto setSizePolicy(ControlId id, SizePolicy policy, std::source_location where = std::source_location::current()) -> void;
        auto arrange(ControlId id, Bounds box, std::source_location where = std::source_location::current()) -> void;
        auto setHitTest(std::function<bool(scene::NodeId, Point)> accepts, std::source_location where = std::source_location::current()) -> void;
        auto setTabOrder(std::span<const ControlId> order, std::source_location where = std::source_location::current()) -> void;

    private:
        friend class fungl::detail::UpdateScope;

        Update(Controls& controls, detail::UpdateScope& scope);
        Controls& controls_;
        detail::UpdateScope& scope_;
        bool active_{};
    };
}

export namespace fungl
{
    // Constrain the owner first so generic lambdas instantiate only for the matching overload.
    template <typename Owner, typename F>
        requires std::same_as<Owner, ui::Controls> && detail::UpdateCallback<F, ui::Update&>
    // NOLINTNEXTLINE(readability-identifier-naming)
    [[nodiscard]] auto update(Owner& controls, F&& callback)
    {
        return detail::UpdateScope::run<ui::Update>(std::forward<F>(callback), controls);
    }

    template <typename SceneOwner, typename ControlOwner, typename F>
        requires std::same_as<SceneOwner, scene::Scene> && std::same_as<ControlOwner, ui::Controls>
                 && detail::UpdateCallback<F, scene::Update&, ui::Update&>
    // NOLINTNEXTLINE(readability-identifier-naming)
    [[nodiscard]] auto update(SceneOwner& scene, ControlOwner& controls, F&& callback)
    {
        return detail::UpdateScope::run<scene::Update, ui::Update>(std::forward<F>(callback), scene, controls);
    }
}
