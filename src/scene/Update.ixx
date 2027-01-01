export module fungl.scene:update;

import std;
import fungl;
import :node_id;
import :node_info;
import :scene;
import :transform_edit;

export extern "C++" namespace fungl::scene
{
    class Update
    {
    public:
        Update(const Update&) = delete;
        Update(Update&&) = delete;
        auto operator=(const Update&) -> Update& = delete;
        auto operator=(Update&&) -> Update& = delete;
        ~Update() = default;

        [[nodiscard]] auto failed() const noexcept -> bool
        {
            return scope_.failed();
        }

        [[nodiscard]] auto addGroup(NodeId parent, std::source_location where = std::source_location::current()) -> NodeId;

        [[nodiscard]] auto add(NodeId parent, const Drawable auto& object, std::source_location where = std::source_location::current()) -> NodeId
        {
            return scope_.apply(where, [&] { return scene_.add(parent, object); });
        }

        auto update(NodeId id, const Drawable auto& object, std::source_location where = std::source_location::current()) -> void
        {
            scope_.apply(where, [&] { return scene_.update(id, object); });
        }

        auto setTransform(NodeId id, Transform2D local, std::source_location where = std::source_location::current()) -> void;
        auto setTransforms(std::span<const TransformEdit> edits, std::source_location where = std::source_location::current()) -> void;
        auto setViewport(NodeId group, std::optional<Viewport> viewport, std::source_location where = std::source_location::current()) -> void;
        auto setCamera(NodeId group, std::optional<Camera> camera, std::source_location where = std::source_location::current()) -> void;
        auto setShader(NodeId id, std::optional<ShaderBinding> shader, std::source_location where = std::source_location::current()) -> void;
        auto setBlend(NodeId id, std::optional<BlendMode> blend, std::source_location where = std::source_location::current()) -> void;
        auto setRenderOrder(NodeId group, RenderOrder order, std::source_location where = std::source_location::current()) -> void;
        auto setVisible(NodeId id, bool visible, std::source_location where = std::source_location::current()) -> void;
        auto moveBefore(NodeId id, std::optional<NodeId> before, std::source_location where = std::source_location::current()) -> void;
        auto reparent(NodeId id, NodeId parent, std::source_location where = std::source_location::current()) -> void;
        auto remove(NodeId id, std::source_location where = std::source_location::current()) -> void;

    private:
        friend class fungl::detail::UpdateScope;

        Update(Scene& scene, detail::UpdateScope& scope);
        Scene& scene_;
        detail::UpdateScope& scope_;
    };
}

export namespace fungl
{
    // Constrain the owner first so generic lambdas instantiate only for the matching overload.
    template <typename Owner, typename F>
        requires std::same_as<Owner, scene::Scene> && detail::UpdateCallback<F, scene::Update&>
    // NOLINTNEXTLINE(readability-identifier-naming)
    [[nodiscard]] auto update(Owner& scene, F&& callback)
    {
        return detail::UpdateScope::run<scene::Update>(std::forward<F>(callback), scene);
    }
}
