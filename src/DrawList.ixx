export module fungl:draw_list;

import std;
import :drawable;
import :graphics;
export import :text_run;

namespace fungl::detail
{
    class TriangleRenderer;
}

export namespace fungl
{
    struct Triangle;
    class Text;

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
            text_.clear();
        }

        // The view is valid until the list is modified or destroyed.
        [[nodiscard]] auto triangles() const noexcept -> std::span<const detail::Triangle>
        {
            return triangles_;
        }

    private:
        friend struct Triangle;
        friend class Text;
        friend class detail::TriangleRenderer;

        std::vector<detail::Triangle> triangles_;
        std::vector<detail::TextRun> text_;
    };
}
