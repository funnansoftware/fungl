export module fungl.scene:node_id;

import std;

export namespace fungl::scene
{
    class Scene;
}

// Keep the dotted module name out of the type's decorated name so
// WINDOWS_EXPORT_ALL_SYMBOLS can export signatures containing NodeId.
export extern "C++" namespace fungl::scene
{
    class NodeId
    {
    public:
        NodeId() noexcept = default;
        [[nodiscard]] auto operator==(const NodeId&) const noexcept -> bool = default;

    private:
        friend class fungl::scene::Scene;
        friend struct std::hash<NodeId>;

        std::size_t slot_{};
        std::uint64_t generation_{};
    };
}

export template <>
struct std::hash<fungl::scene::NodeId>
{
    [[nodiscard]] auto operator()(fungl::scene::NodeId id) const noexcept -> std::size_t
    {
        // Generations are unique across all scenes, including after slot reuse.
        return std::hash<std::uint64_t>{}(id.generation_);
    }
};
