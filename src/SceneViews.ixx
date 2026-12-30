export module fungl:scene_views;

import std;
import :blend_mode;
import :bounds;
import :camera;
import :render_id;
import :render_list;
import :shader_binding;
import :viewport;

// The optional scene module supplies a description in painter order. No node
// or scene pointer is needed by the renderer or held by a submitted frame.
export namespace fungl::detail
{
    class SceneViews
    {
    public:
        SceneViews(const SceneViews&) = delete;
        SceneViews(SceneViews&&) = delete;
        auto operator=(const SceneViews&) -> SceneViews& = delete;
        auto operator=(SceneViews&&) -> SceneViews& = delete;

    protected:
        SceneViews() = default;
        ~SceneViews() = default;

        struct Group
        {
            std::size_t parent{};
            std::optional<Viewport> viewport;
            std::optional<Camera> camera;
            std::optional<ShaderBinding> shader;
            std::optional<BlendMode> blend;
            std::size_t slot{};
        };

        struct Range
        {
            RenderId first;
            std::size_t group{};
        };

        struct Candidate
        {
            RenderId leaf;
            bool beginsRun{};
        };

        struct Description
        {
            // Group zero is the state inherited from the submission. Remaining
            // indices start at one, with each parent preceding its children.
            std::vector<Group> groups;
            std::vector<Range> ranges;
            // Direct leaf siblings only. Core checks the geometry and state of each run.
            std::vector<Candidate> candidates;
        };

        [[nodiscard]] static auto localBounds(const RenderList& list, RenderId id) noexcept -> Bounds;
        static auto attach(RenderList& list, std::shared_ptr<const SceneViews> views) noexcept -> void;
        static auto update(RenderList& list, std::size_t slot, std::optional<Viewport> viewport, std::optional<Camera> camera,
                           const std::optional<ShaderBinding>& shader, std::optional<BlendMode> blend) noexcept -> void;

    private:
        friend class fungl::RenderList;
        virtual auto describe(Description& result) const -> void = 0;
    };
}
