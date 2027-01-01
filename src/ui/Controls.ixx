export module fungl.ui:controls;

import std;
import fungl;
import fungl.scene;
export import :align;
export import :insets;
export import :padding;
export import :row;
export import :column;
export import :grid;
export import :layout;
export import :axis_policy;
export import :size_policy;
export import :group;
export import :panel;
export import :label;
export import :button;
export import :toggle;
export import :control_flags;
export import :choice_item;
export import :choice_mode;
export import :choice_group;
export import :control;
export import :control_id;
export import :target;
export import :view;
export import :paint_kind;
export import :style;
export import :palette;
export import :control_info;
export import :resolved_style;
export import :resolved_palette;
export import :control_state;
export import :paint_context;
export import :activated;
export import :toggled;
export import :chosen;
export import :action;
export import :tab_policy;
export import :tab_exit;
export import :control_hit;
export import :reply;
export import :interaction;
export import :role;
export import :accessible_state;
export import :accessible_node;
export import :paint_failure;
export import :sync_report;
export import :input_suspension;

export extern "C++" namespace fungl::ui
{
    class Update;

    class Controls
    {
    public:
        explicit Controls(scene::Scene& scene);
        Controls(scene::Scene& scene, const Font& font);
        ~Controls();
        Controls(const Controls&) = delete;
        Controls(Controls&&) = delete;
        auto operator=(const Controls&) -> Controls& = delete;
        auto operator=(Controls&&) -> Controls& = delete;

        [[nodiscard]] auto root() const -> ControlId;
        [[nodiscard]] auto add(ControlId parent, Control value) -> std::expected<ControlId, Error>;
        [[nodiscard]] auto add(scene::NodeId parent, Control value) -> std::expected<ControlId, Error>;
        [[nodiscard]] auto contentNode(ControlId id) -> std::expected<scene::NodeId, Error>;
        [[nodiscard]] auto attach(ControlId id, std::optional<scene::NodeId> host) -> std::expected<void, Error>;
        [[nodiscard]] auto move(ControlId id, ControlId parent, std::optional<ControlId> before = {}) -> std::expected<void, Error>;
        [[nodiscard]] auto children(ControlId id) const -> std::expected<std::vector<ControlId>, Error>;
        [[nodiscard]] auto contains(ControlId id) const -> bool;
        [[nodiscard]] auto info(ControlId id) const -> std::expected<ControlInfo, Error>;
        [[nodiscard]] auto remove(ControlId id) -> std::expected<void, Error>;

        [[nodiscard]] auto setName(Target target, std::string_view name) -> std::expected<void, Error>;
        [[nodiscard]] auto setEnabled(Target target, bool enabled) -> std::expected<void, Error>;
        [[nodiscard]] auto setVisible(Target target, bool visible) -> std::expected<void, Error>;
        [[nodiscard]] auto setText(Target target, std::string_view text) -> std::expected<void, Error>;
        [[nodiscard]] auto setChecked(ControlId id, bool checked) -> std::expected<void, Error>;
        [[nodiscard]] auto setSelected(ControlId id, std::optional<std::size_t> index) -> std::expected<void, Error>;
        [[nodiscard]] auto setItem(ControlId id, std::size_t index, ChoiceItem item) -> std::expected<void, Error>;

        [[nodiscard]] auto setStyle(ControlId id, Style style) -> std::expected<void, Error>;
        [[nodiscard]] auto setStyle(ControlId id, PaintKind kind, Style style) -> std::expected<void, Error>;
        [[nodiscard]] auto setPalette(Target target, Palette palette) -> std::expected<void, Error>;
        [[nodiscard]] auto setPalette(ControlId id, PaintKind kind, Palette palette) -> std::expected<void, Error>;
        [[nodiscard]] auto style(ControlId id) const -> std::expected<ResolvedStyle, Error>;
        [[nodiscard]] auto palette(Target target) const -> std::expected<ResolvedPalette, Error>;
        [[nodiscard]] auto setPainter(ControlId id, ControlPainter painter) -> std::expected<void, Error>;
        [[nodiscard]] auto invalidate(ControlId id) -> std::expected<void, Error>;

        [[nodiscard]] auto setLayout(ControlId id, std::optional<Layout> layout) -> std::expected<void, Error>;
        [[nodiscard]] auto setItemLayout(ControlId id, std::optional<Layout> layout) -> std::expected<void, Error>;
        [[nodiscard]] auto setSizePolicy(ControlId id, SizePolicy policy) -> std::expected<void, Error>;
        [[nodiscard]] auto arrange(ControlId id, Bounds box) -> std::expected<void, Error>;
        [[nodiscard]] auto layout(const View& view) -> std::expected<void, Error>;
        [[nodiscard]] auto bounds(Target target) const -> std::expected<Bounds, Error>;
        [[nodiscard]] auto sync(const View& view) -> std::expected<SyncReport, Error>;

        [[nodiscard]] auto setHitTest(std::function<bool(scene::NodeId, Point)> accepts) -> std::expected<void, Error>;
        auto setTabPolicy(TabPolicy policy) -> void;
        [[nodiscard]] auto setTabOrder(std::span<const ControlId> order) -> std::expected<void, Error>;
        [[nodiscard]] auto tabOrder() const -> std::vector<ControlId>;
        [[nodiscard]] auto focus(Target target, const View& view) -> std::expected<bool, Error>;
        [[nodiscard]] auto activate(Target target, const View& view) -> std::expected<Reply, Error>;
        [[nodiscard]] auto interaction() const -> Interaction;
        [[nodiscard]] auto route(const Event& event, const View& view) -> std::expected<Reply, Error>;
        auto cancel() -> void;
        [[nodiscard]] auto suspend() -> InputSuspension;
        [[nodiscard]] auto accessibility(const View& view) -> std::expected<std::vector<AccessibleNode>, Error>;

    private:
        friend class Update;
        [[nodiscard]] auto beginUpdate() -> std::expected<void, Error>;
        auto endUpdate() noexcept -> void;
        std::unique_ptr<Registry> state_;
    };
}
