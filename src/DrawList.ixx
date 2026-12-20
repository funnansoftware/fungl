export module fungl:draw_list;

import std;
import :drawable;
import :graphics;
import :point;
import :texture_rect;
export import :texture_run;

namespace fungl::detail
{
    [[nodiscard]] auto textureRuns(const DrawList& list) noexcept -> std::span<const TextureRun>;
}

export namespace fungl
{
    struct Triangle;
    struct Sprite;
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
            textures_.clear();
        }

        // The view is valid until the list is modified or destroyed.
        [[nodiscard]] auto triangles() const noexcept -> std::span<const detail::Triangle>
        {
            return triangles_;
        }

    private:
        friend struct Triangle;
        friend struct Sprite;
        friend class Text;
        friend auto detail::textureRuns(const DrawList& list) noexcept -> std::span<const detail::TextureRun>;

        [[nodiscard]] static constexpr auto makeQuad(Point position, Size size, Color color, TextureRect rect) noexcept -> std::array<Vertex, 4>
        {
            const float right = position.x + static_cast<float>(size.width);
            const float bottom = position.y + static_cast<float>(size.height);
            const float u0 = static_cast<float>(rect.x);
            const float v0 = static_cast<float>(rect.y);
            const float u1 = static_cast<float>(rect.x + rect.width);
            const float v1 = static_cast<float>(rect.y + rect.height);
            return {
                Vertex{position.x, position.y, color, {u0, v0}},
                Vertex{right, position.y, color, {u1, v0}},
                Vertex{right, bottom, color, {u1, v1}},
                Vertex{position.x, bottom, color, {u0, v1}},
            };
        }

        auto drawQuad(const std::array<Vertex, 4>& vertices, detail::TextureRun::Source source) -> void
        {
            const auto first = std::size(triangles_);
            const auto& [a, b, c, d] = vertices;
            triangles_.push_back({a, b, c});
            triangles_.push_back({a, c, d});

            // A shape or a different texture ends the batch, preserving painter's order.
            if (!std::empty(textures_))
            {
                auto& previous = textures_.back();

                if (previous.firstTriangle + previous.triangleCount == first && previous.source == source)
                {
                    previous.triangleCount += 2;
                    return;
                }
            }

            textures_.push_back({first, 2, std::move(source)});
        }

        std::vector<detail::Triangle> triangles_;
        std::vector<detail::TextureRun> textures_;
    };
}

namespace fungl::detail
{
    auto textureRuns(const DrawList& list) noexcept -> std::span<const TextureRun>
    {
        return list.textures_;
    }
}
