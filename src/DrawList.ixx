export module fungl:draw_list;

import std;
import :drawable;
import :error;
import :graphics;
import :point;
import :texture_rect;
export import :texture_run;

namespace fungl::detail
{
    [[nodiscard]] extern auto TextureRuns(const DrawList& list) noexcept -> std::span<const TextureRun>;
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

        constexpr auto clear() noexcept -> void
        {
            triangles_.clear();
            textures_.clear();
            error_.reset();
        }

        // A composite drawable can record several failures. Keep the first until clear().
        [[nodiscard]] auto status() const -> std::expected<void, Error>
        {
            if (error_)
            {
                return std::unexpected{*error_};
            }

            return {};
        }

        // The view is valid until the list is modified or destroyed.
        [[nodiscard]] constexpr auto triangles() const noexcept -> std::span<const detail::Triangle>
        {
            return triangles_;
        }

    private:
        friend struct Triangle;
        friend struct Sprite;
        friend class Text;
        friend auto detail::TextureRuns(const DrawList& list) noexcept -> std::span<const detail::TextureRun>;

        auto recordError(Error error) -> void
        {
            if (!error_)
            {
                error_ = std::make_shared<const Error>(std::move(error));
            }
        }

        [[nodiscard]] static constexpr auto makeQuad(Point position, Size size, Color color, TextureRect rect) noexcept -> std::array<Vertex, 4>
        {
            const float right = position.x + static_cast<float>(size.width);
            const float bottom = position.y + static_cast<float>(size.height);
            const auto u0 = static_cast<float>(rect.x);
            const auto v0 = static_cast<float>(rect.y);
            const auto u1 = static_cast<float>(rect.x + rect.width);
            const auto v1 = static_cast<float>(rect.y + rect.height);
            return {
                Vertex{.x = position.x, .y = position.y, .color = color, .texCoord = {.x = u0, .y = v0}},
                Vertex{.x = right, .y = position.y, .color = color, .texCoord = {.x = u1, .y = v0}},
                Vertex{.x = right, .y = bottom, .color = color, .texCoord = {.x = u1, .y = v1}},
                Vertex{.x = position.x, .y = bottom, .color = color, .texCoord = {.x = u0, .y = v1}},
            };
        }

        // Take the source by reference. Most quads extend the previous run and need no copy.
        template <typename T>
        auto drawQuad(const std::array<Vertex, 4>& vertices, const std::shared_ptr<const T>& source) -> void
        {
            const auto first = std::size(triangles_);
            const auto& [a, b, c, d] = vertices;
            triangles_.push_back({a, b, c});
            triangles_.push_back({a, c, d});

            // A shape or a different texture ends the batch, preserving painter's order.
            if (!std::empty(textures_))
            {
                auto& previous = textures_.back();
                const auto* current = std::get_if<std::shared_ptr<const T>>(&previous.source);

                if (previous.firstTriangle + previous.triangleCount == first && current != nullptr && *current == source)
                {
                    previous.triangleCount += 2;
                    return;
                }
            }

            textures_.push_back({.firstTriangle = first, .triangleCount = 2, .source = source});
        }

        std::vector<detail::Triangle> triangles_;
        std::vector<detail::TextureRun> textures_;
        std::shared_ptr<const Error> error_;
    };
}

namespace fungl::detail
{
    auto TextureRuns(const DrawList& list) noexcept -> std::span<const TextureRun>
    {
        return list.textures_;
    }
}
