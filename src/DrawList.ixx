export module fungl:draw_list;

import std;
import :drawable;
import :graphics;

export namespace fungl
{
    struct Triangle;

    class DrawList
    {
    public:
        auto draw(const Drawable auto& object) -> void
        {
            object.draw(*this);
        }

        auto clear() noexcept -> void
        {
            triangles_.clear();
        }

        // The view is valid until the list is modified or destroyed.
        [[nodiscard]] auto triangles() const noexcept -> std::span<const detail::Triangle>
        {
            return triangles_;
        }

    private:
        friend struct Triangle;
        std::vector<detail::Triangle> triangles_;
    };
}
