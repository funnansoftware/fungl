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

        std::size_t slot_{};
        std::uint64_t generation_{};
    };
}
