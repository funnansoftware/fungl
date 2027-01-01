module fungl.ui:registry;

import std;
import fungl;
import fungl.scene;
import :controls;

extern "C++" namespace fungl::ui
{
    [[nodiscard]] extern auto Invalid(std::string_view operation, std::string_view reason) -> std::unexpected<Error>;
    [[nodiscard]] extern auto ValidColor(std::optional<Color> color) -> bool;
    [[nodiscard]] extern auto Valid(const Layout& layout) -> bool;
    [[nodiscard]] extern auto Valid(const SizePolicy& policy) -> bool;
    [[nodiscard]] extern auto Valid(Padding padding) -> bool;
    [[nodiscard]] extern auto Valid(Bounds box) -> bool;
    [[nodiscard]] extern auto Reserved(PaintKind kind, float width) -> float;
    [[nodiscard]] extern auto Offset(Align align, float space) -> float;

    // The registry partition shares these types with the implementation units.
    // NOLINTBEGIN(misc-use-internal-linkage)
    struct Measure
    {
        Point minimum{};
        Point preferred{};
        [[nodiscard]] auto operator==(const Measure&) const -> bool = default;
    };

    // Keep the prepared text alive across unrelated color and focus changes.
    struct Caption
    {
        static constexpr float BitmapSize = 8;

        Text text;
        float baseSize{BitmapSize};
        Point fit{.x = 1, .y = 1};
    };

    struct Painted
    {
        Size canvas;
        Point extent;
        float scale;
        EnumFlags<ControlState> state;
        ResolvedStyle style;
        ResolvedPalette palette;
        [[nodiscard]] auto operator==(const Painted&) const -> bool = default;
    };

    struct Part
    {
        Target target;
        scene::NodeId drawing;
        scene::NodeId hit;
        Bounds box{};
        Size metrics{};
        Caption caption;
        std::optional<Painted> painted;
        bool dirty{true};
        bool stale{true};
    };

    struct Record
    {
        ControlId id;
        ControlInfo data{};
        std::vector<ControlId> children;
        std::optional<PaintKind> kind;
        ControlPainter painter;
        // The branch's leaves use parent coordinates. Only the child group translates the local origin.
        scene::NodeId branch;
        scene::NodeId body;
        std::optional<scene::NodeId> content;
        std::optional<Bounds> detachedBox;
        std::vector<Part> parts;
        // Skip ancestors without an inherited rule or a caption surface.
        std::optional<ControlId> themeParent;
        ResolvedStyle style;
        ResolvedPalette palette;
        Measure measured;
        Bounds box{};
        Bounds absolute{};
        bool needsMeasure{true};
        bool needsArrange{true};
        bool needsPlacement{true};
        bool boundsStale{true};
        bool layoutHidden{};
        bool placed{};
        bool failed{};
        bool suppressed{};

        [[nodiscard]] auto choices() const -> const ChoiceGroup*
        {
            return std::get_if<ChoiceGroup>(&data.value);
        }

        [[nodiscard]] auto interactive() const -> bool
        {
            return kind == PaintKind::Button || kind == PaintKind::Toggle || kind == PaintKind::ChoiceItem;
        }

        [[nodiscard]] auto solid() const -> bool
        {
            const auto* panel = std::get_if<Panel>(&data.value);
            return interactive() || (panel != nullptr && panel->solid);
        }

        [[nodiscard]] auto flags(Target target) const -> EnumFlags<ControlFlags>
        {
            auto result = data.effectiveFlags;

            if (target.item)
            {
                result.set(choices()->items[*target.item].flags);
            }

            return result;
        }

        [[nodiscard]] auto text(Target target) const -> std::string_view;
        [[nodiscard]] auto name(Target target) const -> std::string_view;
        [[nodiscard]] auto checked(Target target) const -> bool;
        [[nodiscard]] auto colors(Target target) const -> ResolvedPalette;
    };

    struct Sequence
    {
        enum class Kind : std::uint8_t
        {
            Mouse,
            Touch,
            Key
        };
        Kind kind;
        std::uint64_t device;
        std::uint64_t code;
        [[nodiscard]] auto operator==(const Sequence&) const -> bool = default;
    };

    struct PickResult
    {
        std::optional<ControlHit> control = std::nullopt;
        std::optional<scene::Pick> hit = std::nullopt;
    };

    struct Hover
    {
        detail::SceneVersion scene;
        Point position;
        Size size;
        ViewMapping mapping;
        std::optional<Target> target;
    };

    struct PaintPass
    {
        detail::SceneVersion scene;
        View view;
        Interaction input;

        [[nodiscard]] auto matches(detail::SceneVersion revision, const View& current, const Interaction& state) const -> bool
        {
            return scene == revision && view.size == current.size && view.pixelDensity == current.pixelDensity && view.scale == current.scale
                   && input.hovered == state.hovered && input.focused == state.focused && input.pressed == state.pressed && input.armed == state.armed
                   && view.mapping == current.mapping;
        }
    };

    struct Registry
    {
        explicit Registry(scene::Scene& owner, const Font* font);
        ~Registry();
        Registry(const Registry&) = delete;
        Registry(Registry&&) = delete;
        auto operator=(const Registry&) -> Registry& = delete;
        auto operator=(Registry&&) -> Registry& = delete;

        scene::Scene& scene;
        std::optional<detail::SceneVersion> verified;
        Caption prototype;
        float defaultSize{ResolvedStyle::DefaultFontSize};
        Size dots{};
        std::vector<Record> records;
        std::vector<std::size_t> free;
        std::vector<ControlId> order;
        std::vector<ControlId> themeWork;
        std::unordered_map<scene::NodeId, Target> hits;
        std::unordered_set<scene::NodeId> drawings;
        std::unordered_map<scene::NodeId, ControlId> contents;
        std::function<bool(scene::NodeId, Point)> accepts;
        std::vector<ControlId> explicitOrder;
        TabPolicy policy{};
        Interaction input{};
        std::optional<Target> cursor;
        std::optional<std::size_t> gap;
        std::optional<Target> saved;
        std::optional<Target> selectionFocus;
        bool restoring{};
        std::optional<Point> mouse;
        std::optional<Hover> hoverCache;
        Point pointer{};
        std::optional<Sequence> active;
        std::vector<Sequence> owned;
        std::size_t suspensions{};
        std::size_t updates{};
        bool callback{};
        std::optional<Error> callbackError;
        bool structure{true};
        bool pending{true};
        bool layoutReady{};
        bool paintPending{};
        std::optional<PaintPass> lastPaint;
        std::vector<ControlId> unplaced;
        float scale{};

        [[nodiscard]] auto root() const -> ControlId
        {
            return records.front().id;
        }

        [[nodiscard]] auto at(ControlId id) -> Record&
        {
            return records[id.slot_];
        }

        [[nodiscard]] auto at(ControlId id) const -> const Record&
        {
            return records[id.slot_];
        }

        [[nodiscard]] auto part(Target target) -> Part&
        {
            return at(target.id).parts[target.item.value_or(0)];
        }

        [[nodiscard]] auto contains(ControlId id) const -> bool;
        [[nodiscard]] auto live(const Record& record) const -> bool;
        auto acceptMembership(detail::SceneVersion prior) noexcept -> void;
        [[nodiscard]] auto check(Target target, std::string_view operation, bool edit = true) const -> std::expected<void, Error>;
        [[nodiscard]] auto checking(std::string_view operation) const -> std::expected<void, Error>;
        [[nodiscard]] auto host(scene::NodeId node, std::optional<ControlId> child = {}) const -> std::expected<void, Error>;
        [[nodiscard]] auto add(ControlId parent, std::optional<scene::NodeId> node, Control value) -> std::expected<ControlId, Error>;
        [[nodiscard]] auto ensureRoot() -> std::expected<void, Error>;
        [[nodiscard]] auto attachNodes(Record& entry, scene::NodeId parent) -> std::expected<void, Error>;
        [[nodiscard]] auto descendants(ControlId id) const -> std::vector<ControlId>;
        [[nodiscard]] auto under(ControlId child, ControlId parent, bool ordinary = false) const -> bool;
        auto erase(ControlId id) -> void;
        auto eraseOrphans() -> void;
        auto prune() -> void;
        auto reorder() -> void;
        auto inherit(Record& record, std::vector<ControlId>& ancestors) const -> void;
        auto resolve(ControlId id) -> void;
        auto dirty(ControlId id) -> void;
        auto cancelPress() -> void;
        auto forgetFocus() -> void;
        auto cancelUnavailable() -> void;
        [[nodiscard]] auto blocked(ControlId id) const -> bool;
        [[nodiscard]] auto setFlag(Target target, ControlFlags flag, bool enabled) -> std::expected<void, Error>;
        [[nodiscard]] auto changeText(Target target, std::string_view value, bool name) -> std::expected<void, Error>;
        [[nodiscard]] auto measure(const Record& record) const -> Measure;
        [[nodiscard]] auto arrange(Record& record) -> std::expected<void, Error>;
        [[nodiscard]] auto place(const View& view) -> std::expected<void, Error>;
        [[nodiscard]] auto paint(const View& view) -> std::expected<SyncReport, Error>;
        [[nodiscard]] auto paintPart(Record& entry, Part& leaf, float rasterScale) -> std::expected<void, Error>;
        [[nodiscard]] auto state(Target target) const -> EnumFlags<ControlState>;
        [[nodiscard]] auto pick(Point position, const View& view, std::optional<Target> center = {},
                                std::optional<std::span<const scene::Pick>> candidates = {}) -> std::expected<PickResult, Error>;
        [[nodiscard]] auto exposed(Target target, const View& view) -> std::expected<Bounds, Error>;
        [[nodiscard]] auto eligible(Target target, const View& view) -> std::expected<bool, Error>;
        [[nodiscard]] auto recheck(const View& view, bool hover) -> std::expected<void, Error>;
        [[nodiscard]] auto stops() const -> std::vector<Target>;
        [[nodiscard]] auto tab(bool backward, const View& view) -> std::expected<Reply, Error>;
        [[nodiscard]] auto arrow(EventKeyboard::Key code, const View& view) -> std::expected<Reply, Error>;
        [[nodiscard]] auto perform(Target target) -> Reply;
        [[nodiscard]] auto key(const EventKeyboard& event, const View& view) -> std::expected<Reply, Error>;
        [[nodiscard]] auto point(Sequence sequence, Point position, bool press, bool release, const View& view) -> std::expected<Reply, Error>;
        [[nodiscard]] auto route(const Event& event, const View& view) -> std::expected<Reply, Error>;
        auto window(EventWindow::Type type) -> void;
    };

    struct CallbackGuard
    {
        Registry& owner;

        detail::SceneVersion membership;

        explicit CallbackGuard(Registry& registry) : owner{registry}, membership{detail::SceneQueries::membership(registry.scene)}
        {
            owner.callbackError.reset();
            owner.callback = true;
        }

        ~CallbackGuard()
        {
            owner.callback = false;

            // The application can delete a different host during picking or capture.
            // Defer pruning until no traversal holds references to registry entries.
            if (detail::SceneQueries::membership(owner.scene) != membership)
            {
                owner.layoutReady = false;
                owner.pending = true;
            }
        }

        CallbackGuard(const CallbackGuard&) = delete;
        CallbackGuard(CallbackGuard&&) = delete;
        auto operator=(const CallbackGuard&) -> CallbackGuard& = delete;
        auto operator=(CallbackGuard&&) -> CallbackGuard& = delete;
    };

    // NOLINTEND(misc-use-internal-linkage)
}
