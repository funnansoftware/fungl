export module fungl:draw_list;

import std;
import :blend_mode;
import :clip_rect;
import :clip_run;
import :drawable;
import :edge_mode;
import :error;
import :graphics;
import :point;
import :shader_binding;
import :texture_rect;
import :transform_2d;
export import :material_run;

export namespace fungl::detail
{
    class PreparedPath;
}

namespace fungl::detail
{
    struct RenderGeometry;
    [[nodiscard]] extern auto ClipRuns(const DrawList& list) noexcept -> std::span<const ClipRun>;
    [[nodiscard]] extern auto ErrorTriangle(const DrawList& list) noexcept -> std::size_t;
    [[nodiscard]] extern auto MaterialRuns(const DrawList& list) noexcept -> std::span<const MaterialRun>;
    [[nodiscard]] extern auto SubmittedTriangles(const DrawList& list) noexcept -> std::span<const Triangle>;
    [[nodiscard]] extern auto SubmittedTransform(const DrawList& list) noexcept -> Transform2D;
}

export namespace fungl
{
    struct Arc;
    struct Ellipse;
    struct Line;
    struct Triangle;
    struct Sprite;
    class Text;

    class DrawList
    {
    public:
        DrawList() = default;
        ~DrawList() = default;

        // Snapshots own their projected vertices. No callback pointer can escape.
        DrawList(const DrawList& other)
            : triangles_{other.triangles_}, materials_{other.materials_}, curves_{other.curves_}, clips_{other.clips_}, error_{other.error_}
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
                materials_ = std::move(other.materials_);
                curves_ = std::move(other.curves_);
                clips_ = std::move(other.clips_);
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

        // Compose a local drawing with the active placement without changing its clip or material state.
        auto draw(const Drawable auto& object, Transform2D local) -> void
        {
            const auto composed = active_ ? *active_ * local : local;

            if (!detail::IsFinite(composed))
            {
                recordError({.code = ErrorCode::InvalidTransform, .message = "DrawList::draw requires a finite transform"});
                return;
            }

            submit(object, &composed, activeRun_, edges_);
        }

        constexpr auto clear() noexcept -> void
        {
            triangles_.clear();
            materials_.clear();
            curves_.clear();
            clips_.clear();
            error_.reset();
            shared_.reset();
            first_ = 0;
        }

        // A composite drawable can record several failures. Keep the first until clear().
        [[nodiscard]] auto status() const -> std::expected<void, Error>
        {
            if (error_)
            {
                return std::unexpected{error_->diagnostic};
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
        friend struct Arc;
        friend struct Ellipse;
        friend class detail::PreparedPath;
        friend struct detail::RenderGeometry;
        friend struct Line;
        friend struct Triangle;
        friend class RenderList;
        friend struct Sprite;
        friend class Text;
        friend class RenderTarget;
        friend auto detail::ClipRuns(const DrawList& list) noexcept -> std::span<const detail::ClipRun>;
        friend auto detail::ErrorTriangle(const DrawList& list) noexcept -> std::size_t;
        friend auto detail::MaterialRuns(const DrawList& list) noexcept -> std::span<const detail::MaterialRun>;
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

        // A shared transform can span clip, shader and blend changes until another
        // transform or a public read needs world coordinates.
        auto submit(const Drawable auto& object, const Transform2D* transform, const detail::ClipRun* run = nullptr,
                    std::optional<EdgeMode> edges = EdgeMode::Hard) -> void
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
                Restore(DrawList& list, const Transform2D* next, const detail::ClipRun* nextRun, std::optional<EdgeMode> nextEdges) noexcept
                    : list_{list},
                      previous_{std::exchange(list.active_, next)},
                      previousRun_{std::exchange(list.activeRun_, nextRun)},
                      previousEdges_{std::exchange(list.edges_, nextEdges)}
                {
                }

                Restore(const Restore&) = delete;
                Restore(Restore&&) = delete;
                auto operator=(const Restore&) -> Restore& = delete;
                auto operator=(Restore&&) -> Restore& = delete;

                ~Restore()
                {
                    list_.finish(previous_);
                    list_.activeRun_ = previousRun_;
                    list_.edges_ = previousEdges_;
                }

            private:
                DrawList& list_;
                const Transform2D* previous_;
                const detail::ClipRun* previousRun_;
                std::optional<EdgeMode> previousEdges_;
            };

            const Restore restore{*this, transform, run, edges};
            draw(object);
        }

        [[nodiscard]] auto accepts(ShaderInput input) -> bool
        {
            if (activeRun_->shader.isBuiltin() || activeRun_->shader.supports(input))
            {
                return true;
            }

            if (!error_)
            {
                recordError(detail::IncompatibleShader(input));
            }

            return false;
        }

        // Nested target draws can change the clip, shader or blend mode between two list draws.
        auto appendRun(std::size_t first, std::size_t count) -> void
        {
            if (!std::empty(clips_))
            {
                auto& previous = clips_.back();

                if (previous.firstTriangle + previous.triangleCount == first && previous.clip == activeRun_->clip
                    && previous.shader == activeRun_->shader && previous.blend == activeRun_->blend)
                {
                    previous.triangleCount += count;
                    return;
                }
            }

            clips_.push_back(
                {.firstTriangle = first, .triangleCount = count, .clip = activeRun_->clip, .shader = activeRun_->shader, .blend = activeRun_->blend});
        }

        auto appendRunTriangle(const detail::Triangle& triangle) -> void
        {
            if (!accepts(ShaderInput::Fill))
            {
                return;
            }

            const auto first = std::size(triangles_);
            triangles_.push_back(triangle);

            try
            {
                appendRun(first, 1);
            }
            catch (...)
            {
                triangles_.pop_back();
                throw;
            }
        }

        auto appendTriangle(const detail::Triangle& triangle) -> void
        {
            if (activeRun_ == nullptr)
            {
                triangles_.push_back(triangle);
                return;
            }

            appendRunTriangle(triangle);
        }

        // Preserve the position of a failed capture even when it emitted no geometry.
        struct RecordedError
        {
            Error diagnostic;
            std::size_t triangle;
        };

        auto recordError(Error error) -> void
        {
            if (!error_)
            {
                error_ = std::make_shared<const RecordedError>(RecordedError{.diagnostic = std::move(error), .triangle = std::size(triangles_)});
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
        auto drawQuad(const std::array<Vertex, 4>& vertices, const std::shared_ptr<T>& source) -> void
        {
            using Stored = std::shared_ptr<const std::remove_const_t<T>>;
            constexpr auto input = std::same_as<std::remove_const_t<T>, detail::TextMask> ? ShaderInput::Text : ShaderInput::Sprite;

            if (activeRun_ != nullptr && !accepts(input))
            {
                return;
            }

            appendQuad<Stored>(vertices, source);
        }

        // A retained drawable can mix hard meshes, textured quads and curves.
        // Only curves with inherited edges need an alternate geometry on replay.
        struct Curve
        {
            std::size_t first;
            std::size_t end;
            std::array<Vertex, 4> quad;
        };

        [[nodiscard]] static constexpr auto curveQuad(Point center, Point radii, Color color) noexcept -> std::array<Vertex, 4>
        {
            const auto a = center - radii;
            const auto c = center + radii;
            const auto vertex = [&](float x, float y) { return Vertex{.x = x, .y = y, .color = color}; };
            return {vertex(a.x, a.y), vertex(c.x, a.y), vertex(c.x, c.y), vertex(a.x, c.y)};
        }

        auto drawAnalytic(const std::array<Vertex, 4>& vertices, const detail::MaterialRun::Analytic& shape) -> void
        {
            if (activeRun_ != nullptr && !activeRun_->shader.isBuiltin())
            {
                recordError(detail::MaterialRun::incompatibleShader());
                return;
            }

            appendQuad<detail::MaterialRun::Analytic>(vertices, shape);
        }

        template <typename Stored>
        auto appendQuad(const std::array<Vertex, 4>& vertices, const auto& source) -> void
        {
            const auto first = std::size(triangles_);
            bool extend{};

            if (!std::empty(materials_))
            {
                const auto& previous = materials_.back();
                const auto* current = std::get_if<Stored>(&previous.source);
                extend = previous.firstTriangle + previous.triangleCount == first && current != nullptr && *current == source;
            }

            if (!extend)
            {
                materials_.push_back({.firstTriangle = first, .source = source});
            }

            // Publish both triangles together. A failed allocation must not leave a
            // partial quad that a later draw would interpret as untextured geometry.
            try
            {
                const auto& [a, b, c, d] = vertices;
                triangles_.push_back({a, b, c});
                triangles_.push_back({a, c, d});

                if (activeRun_ != nullptr)
                {
                    appendRun(first, 2);
                }
            }
            catch (...)
            {
                triangles_.resize(first);

                if (!extend)
                {
                    materials_.pop_back();
                }

                throw;
            }

            materials_.back().triangleCount += 2;
        }

        mutable std::vector<detail::Triangle> triangles_;
        mutable std::optional<Transform2D> shared_;
        std::vector<detail::MaterialRun> materials_;
        std::vector<Curve> curves_;
        std::vector<detail::ClipRun> clips_;
        const detail::ClipRun* activeRun_{};
        std::optional<EdgeMode> edges_{EdgeMode::Hard};
        std::shared_ptr<const RecordedError> error_;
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

    auto ClipRuns(const DrawList& list) noexcept -> std::span<const ClipRun>
    {
        return list.clips_;
    }

    auto ErrorTriangle(const DrawList& list) noexcept -> std::size_t
    {
        return list.error_ ? list.error_->triangle : std::size(list.triangles_);
    }

    auto MaterialRuns(const DrawList& list) noexcept -> std::span<const MaterialRun>
    {
        return list.materials_;
    }
}
