export module fungl.scene:scene;

import std;
import fungl;
import :node_id;
import :node_info;
import :pick;
import :transform_edit;

// Shared with the UI module. The root generation distinguishes replacement
// scenes, including move assignment and reuse of a scene's address.
export extern "C++" namespace fungl::detail
{
    struct SceneVersion
    {
        scene::NodeId root;
        std::uint64_t revision{};
        [[nodiscard]] auto operator==(const SceneVersion&) const noexcept -> bool = default;
    };

    struct SceneQueries
    {
        [[nodiscard]] static auto membership(const scene::Scene& scene) noexcept -> SceneVersion;
        [[nodiscard]] static auto picking(const scene::Scene& scene) noexcept -> SceneVersion;
        [[nodiscard]] static auto candidates(const scene::Scene& scene, std::span<const Point> points, Size windowSize, const ViewMapping& view)
            -> std::optional<std::vector<std::vector<scene::Pick>>>;
    };
}

export namespace fungl::scene
{
    class Scene
    {
    public:
        Scene();
        ~Scene();
        Scene(const Scene&) = delete;
        Scene(Scene&&) noexcept;
        auto operator=(const Scene&) -> Scene& = delete;
        auto operator=(Scene&&) noexcept -> Scene&;

        [[nodiscard]] auto root() const -> NodeId;
        [[nodiscard]] auto addGroup(NodeId parent) -> std::expected<NodeId, Error>;

        [[nodiscard]] auto add(NodeId parent, const Drawable auto& object) -> std::expected<NodeId, Error>
        {
            if (auto result = checkGroup(parent, "add"); !result)
            {
                return std::unexpected{std::move(result.error())};
            }

            // Capture can move the tree. The moved-from scene remains usable and
            // append must still check the original parent and clean up the entry.
            // NOLINTNEXTLINE(clang-analyzer-cplusplus.Move)
            return append(parent, items_.add(object));
        }

        [[nodiscard]] auto update(NodeId id, const Drawable auto& object) -> std::expected<void, Error>
        {
            auto entry = renderId(id);

            if (!entry)
            {
                return std::unexpected{std::move(entry.error())};
            }

            // RenderList checks the render ID again before replacing the capture.
            return finishUpdate(id, items_.update(*entry, object));
        }

        [[nodiscard]] auto setTransform(NodeId id, Transform2D local) -> std::expected<void, Error>;
        // Apply one final pose atomically. All inputs must be valid. The last edit to each node wins.
        [[nodiscard]] auto setTransforms(std::span<const TransformEdit> edits) -> std::expected<void, Error>;
        [[nodiscard]] auto setViewport(NodeId group, std::optional<Viewport> viewport) -> std::expected<void, Error>;
        [[nodiscard]] auto setCamera(NodeId group, std::optional<Camera> camera) -> std::expected<void, Error>;
        [[nodiscard]] auto setShader(NodeId id, std::optional<ShaderBinding> shader) -> std::expected<void, Error>;
        [[nodiscard]] auto setBlend(NodeId id, std::optional<BlendMode> blend) -> std::expected<void, Error>;
        // Optimized permits reordering direct leaf children whose drawing order does not matter.
        [[nodiscard]] auto setRenderOrder(NodeId group, RenderOrder order) -> std::expected<void, Error>;
        [[nodiscard]] auto setVisible(NodeId id, bool visible) -> std::expected<void, Error>;
        [[nodiscard]] auto moveBefore(NodeId id, std::optional<NodeId> before) -> std::expected<void, Error>;
        [[nodiscard]] auto reparent(NodeId id, NodeId parent) -> std::expected<void, Error>;
        [[nodiscard]] auto remove(NodeId id) -> std::expected<void, Error>;
        auto clear() noexcept -> void;

        [[nodiscard]] auto node(NodeId id) const -> std::expected<NodeInfo, Error>;
        [[nodiscard]] auto children(NodeId parent) const -> std::expected<std::vector<NodeId>, Error>;
        // Map coordinates local to a node, including its own view and placement, independently of visibility.
        [[nodiscard]] auto viewMapping(NodeId id, const ViewMapping& view) const -> std::expected<ViewMapping, Error>;
        // Local geometry is independent of visibility. Window bounds include the view, placement and clipping.
        [[nodiscard]] auto localBounds(NodeId leaf) const -> std::expected<Bounds, Error>;
        [[nodiscard]] auto bounds(NodeId id, Size windowSize, const ViewMapping& view) const -> std::expected<Bounds, Error>;
        // Test visible leaves front to back. A custom test can reject a local box hit and try the next leaf.
        [[nodiscard]] auto pick(Point position, Size windowSize, const ViewMapping& view,
                                const std::function<bool(NodeId, Point)>& accepts = {}) const -> std::optional<Pick>;
        [[nodiscard]] auto contains(NodeId id) const noexcept -> bool;
        [[nodiscard]] auto size() const noexcept -> std::size_t;
        [[nodiscard]] auto empty() const noexcept -> bool;
        [[nodiscard]] auto renderList() const noexcept -> const RenderList&;

    private:
        friend struct detail::SceneQueries;
        struct State;

        [[nodiscard]] auto checkGroup(NodeId group, std::string_view operation) const -> std::expected<void, Error>;
        [[nodiscard]] auto append(NodeId parent, RenderId entry) -> std::expected<NodeId, Error>;
        [[nodiscard]] auto renderId(NodeId id) const -> std::expected<RenderId, Error>;
        [[nodiscard]] auto finishUpdate(NodeId id, std::expected<void, Error> result) const -> std::expected<void, Error>;

        // The list itself must survive clear and moves while a capture is running.
        RenderList items_;
        mutable std::shared_ptr<State> state_;
    };
}
