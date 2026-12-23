export module fungl:draw_list;

import std;
import :drawable;
import :error;
import :graphics;
import :point;
import :texture_rect;
import :transform_2d;
export import :texture_run;

namespace fungl::detail
{
    [[nodiscard]] extern auto TextureRuns(const DrawList& list) noexcept -> std::span<const TextureRun>;
    [[nodiscard]] extern auto SubmittedTriangles(const DrawList& list) noexcept -> std::span<const Triangle>;
    [[nodiscard]] extern auto SubmittedTransform(const DrawList& list) noexcept -> Transform2D;
}

export namespace fungl
{
    struct Triangle;
    struct Sprite;
    class Text;

    class DrawList
    {
    public:
        DrawList() = default;
        ~DrawList() = default;

        // Snapshots own their projected vertices. No callback pointer can escape.
        DrawList(const DrawList& other) : triangles_{other.triangles_}, textures_{other.textures_}, error_{other.error_}
        {
            other.projectPending(triangles_);
        }

        auto operator=(const DrawList& other) -> DrawList&
        {
            return *this = DrawList{other};
        }

        DrawList(DrawList&& other) noexcept
        {
            *this = std::move(other);
        }

        // Frame swaps move the geometry. Each active callback stays with its list.
        // Only a homogeneous completed segment can carry a matrix across a swap.
        auto operator=(DrawList&& other) noexcept -> DrawList&
        {
            if (this != &other)
            {
                if (other.active_ != nullptr || (other.shared_ && (active_ != nullptr || other.end_ != std::size(other.triangles_))))
                {
                    other.materialize();
                }

                triangles_ = std::move(other.triangles_);
                textures_ = std::move(other.textures_);
                error_ = std::move(other.error_);
                shared_ = std::exchange(other.shared_, std::nullopt);
                end_ = other.end_;
                first_ = std::size(triangles_);
                other.first_ = 0;
            }

            return *this;
        }

        auto draw(const Drawable auto& object) -> void
        {
            object.draw(*this);
        }

        constexpr auto clear() noexcept -> void
        {
            triangles_.clear();
            textures_.clear();
            error_.reset();
            shared_.reset();
            first_ = 0;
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
            if (shared_ || active_ != nullptr)
            {
                materialize();
            }

            return triangles_;
        }

    private:
        friend struct Triangle;
        friend struct Sprite;
        friend class Text;
        friend class Window;
        friend auto detail::TextureRuns(const DrawList& list) noexcept -> std::span<const detail::TextureRun>;
        friend auto detail::SubmittedTriangles(const DrawList& list) noexcept -> std::span<const detail::Triangle>;
        friend auto detail::SubmittedTransform(const DrawList& list) noexcept -> Transform2D;

        static constexpr auto project(std::span<detail::Triangle> range, const Transform2D& t) noexcept -> void
        {
            for (auto& triangle : range)
            {
                for (auto& v : triangle)
                {
                    const float x = v.x;
                    v.x = (t.xx * x) + (t.xy * v.y) + t.tx;
                    v.y = (t.yx * x) + (t.yy * v.y) + t.ty;
                }
            }
        }

        constexpr auto projectPending(std::span<detail::Triangle> triangles) const noexcept -> void
        {
            if (shared_)
            {
                project(triangles.first(end_), *shared_);
            }
            else if (active_ != nullptr)
            {
                project(triangles.subspan(first_), *active_);
            }
        }

        constexpr auto materialize() const noexcept -> void
        {
            projectPending(triangles_);
            shared_.reset();
            first_ = std::size(triangles_);
        }

        auto finish(const Transform2D* previous) noexcept -> void
        {
            if (active_ != nullptr && previous == nullptr && first_ == 0 && !std::empty(triangles_))
            {
                shared_ = *active_;
                end_ = std::size(triangles_);
            }
            else
            {
                materialize();
            }

            active_ = previous;
            first_ = std::size(triangles_);
        }

        // Scope only explicit transforms and nested overrides. A shared prefix can
        // grow across calls until another state or a public read needs world space.
        auto submit(const Drawable auto& object, const Transform2D* transform) -> void
        {
            if (shared_ && transform != nullptr && *shared_ == *transform && end_ == std::size(triangles_))
            {
                shared_.reset();
                first_ = 0;
            }
            else
            {
                materialize();
            }

            class Restore
            {
            public:
                Restore(DrawList& list, const Transform2D* next) noexcept : list_{list}, previous_{std::exchange(list.active_, next)}
                {
                }

                Restore(const Restore&) = delete;
                Restore(Restore&&) = delete;
                auto operator=(const Restore&) -> Restore& = delete;
                auto operator=(Restore&&) -> Restore& = delete;

                ~Restore()
                {
                    list_.finish(previous_);
                }

            private:
                DrawList& list_;
                const Transform2D* previous_;
            };

            const Restore restore{*this, transform};
            draw(object);
        }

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

        mutable std::vector<detail::Triangle> triangles_;
        mutable std::optional<Transform2D> shared_;
        std::vector<detail::TextureRun> textures_;
        std::shared_ptr<const Error> error_;
        std::size_t end_{};
        const Transform2D* active_{};
        mutable std::size_t first_{};
    };
}

namespace fungl::detail
{
    auto SubmittedTriangles(const DrawList& list) noexcept -> std::span<const Triangle>
    {
        return list.triangles_;
    }

    auto SubmittedTransform(const DrawList& list) noexcept -> Transform2D
    {
        // A pending prefix followed by ordinary geometry is resolved on
        // the CPU when the frame moves to the renderer.
        return list.shared_ && list.end_ == std::size(list.triangles_) ? *list.shared_ : Transform2D{};
    }

    auto TextureRuns(const DrawList& list) noexcept -> std::span<const TextureRun>
    {
        return list.textures_;
    }
}
