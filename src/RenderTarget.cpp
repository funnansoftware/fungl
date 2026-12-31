module fungl;

import std;
import :clip_rect;
import :frame;
import :render_surface;
import :resolved_state;
import :transform_2d;
import :view_mapping;

namespace fungl
{
    auto RenderTarget::isOpen() const noexcept -> bool
    {
        return surface_ && !surface_->closeRequested;
    }

    auto RenderTarget::clear(Color color) noexcept -> void
    {
        if (isOpen())
        {
            surface_->clearColor = color;
            surface_->pending.clear();
        }
    }

    RenderScope::RenderScope(RenderTarget& target, const RenderState& state) : surface_{target.surface_}
    {
        target.statePush(state);
    }

    RenderScope::~RenderScope() noexcept
    {
        if (const auto surface = surface_.lock())
        {
            surface->statePop();
        }
    }

    auto RenderTarget::activeState() const noexcept -> const detail::ResolvedState*
    {
        return surface_ && !std::empty(surface_->states) ? &surface_->states.back().resolved : nullptr;
    }

    auto RenderTarget::currentState() const noexcept -> const detail::ResolvedState&
    {
        if (const auto* state = activeState())
        {
            return *state;
        }

        static const detail::ResolvedState empty;
        return surface_ ? surface_->root : empty;
    }

    auto RenderTarget::statePush(const RenderState& state) -> void
    {
        if (!isOpen())
        {
            return;
        }

        // Resolving a mask can allocate and invoke a new-handler that moves the target.
        const auto owner = surface_;
        auto& states = owner->states;
        detail::StateEntry entry{.local = state, .resolved = detail::ResolveState(currentState(), state)};

        if (std::size(states) < states.capacity()) [[likely]]
        {
            states.push_back(std::move(entry));
            return;
        }

        // A new-handler can move the target or grow this same stack. Allocate
        // separately and take no iterators into the live stack until it returns.
        // The count constructor lets a debug iterator allocation throw.
        std::vector<detail::StateEntry> storage(0);

        while (std::size(states) == states.capacity())
        {
            storage.reserve(std::max(1UZ, std::size(states) * 2));

            if (storage.capacity() > states.capacity())
            {
                for (auto& previous : states)
                {
                    storage.push_back(std::move(previous));
                }

                states.swap(storage);
            }
        }

        owner->states.push_back(std::move(entry));
    }

    auto RenderTarget::statePop() noexcept -> void
    {
        if (surface_)
        {
            surface_->statePop();
        }
    }

    auto RenderTarget::viewMapping() const -> std::expected<ViewMapping, Error>
    {
        if (!isOpen())
        {
            return std::unexpected{Error{.code = ErrorCode::WindowOperationFailed, .message = "Cannot map a closed target"}};
        }

        if (auto dimensions = size(); !dimensions)
        {
            return std::unexpected{std::move(dimensions.error())};
        }

        const auto& state = currentState();

        if (state.clip && !detail::IsFinite(*state.clip))
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidClip, .message = "Viewport edges and mask must be finite"}};
        }

        if (!detail::IsFinite(state.transform))
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidTransform, .message = "Invalid camera or transform"}};
        }

        return detail::MakeViewMapping(state, surface_->logicalSize);
    }

    auto RenderTarget::borrowForShape() noexcept -> DrawList*
    {
        if (!isOpen() || surface_->pending.immediate.active_ != nullptr)
        {
            return nullptr;
        }

        return &surface_->pending.immediate;
    }

    auto RenderTarget::pendingDrawList() noexcept -> std::shared_ptr<DrawList>
    {
        if (!isOpen())
        {
            return {};
        }

        // Keep the list alive even if a custom drawable closes the target.
        return {surface_, &surface_->pending.immediate};
    }

    // On a mixed segment, project simple shapes as they are written. Complex
    // outlines still need the original local-space tessellator and range path.
    auto RenderTarget::emitProjected(DrawList& list, const auto& object, const Transform2D& transform) -> void
    {
        const auto project = [&](Point p)
        {
            return Point{.x = (transform.xx * p.x) + (transform.xy * p.y) + transform.tx,
                         .y = (transform.yx * p.x) + (transform.yy * p.y) + transform.ty};
        };
        using T = std::remove_cvref_t<decltype(object)>;

        if constexpr (std::same_as<T, Rectangle>)
        {
            if (object.size.width <= 0 || object.size.height <= 0)
            {
                return;
            }

            if (!object.outline.visible() && !object.rounded())
            {
                const auto [a, b, c, d] = object.corners(0);
                const auto topLeft = project(a);
                const auto bottomRight = project(c);
                list.draw(Triangle{topLeft, project(b), bottomRight, object.color});
                list.draw(Triangle{topLeft, bottomRight, project(d), object.color});
                return;
            }
        }
        else if constexpr (std::same_as<T, Triangle>)
        {
            if (!object.outline.visible())
            {
                auto vertices = object.vertices;

                for (auto& vertex : vertices)
                {
                    const auto p = project({vertex.x, vertex.y});
                    vertex.x = p.x;
                    vertex.y = p.y;
                }

                list.triangles_.push_back(vertices);
                return;
            }
        }
        else if constexpr (std::same_as<T, Circle>)
        {
            if (!object.outline.visible() && object.edges != EdgeMode::Smooth)
            {
                emitProjected(list, Ellipse{object.center, object.radius, object.radius, object.color, {}}, transform);
                return;
            }
        }
        else if constexpr (std::same_as<T, Ellipse>)
        {
            if (!object.outline.visible() && object.edges != EdgeMode::Smooth)
            {
                const int segments = object.segmentCount();

                if (segments > 0)
                {
                    const auto center = project(object.center);
                    object.template drawContour<false>(segments, nullptr, object.directionSampler(segments), [&](Point from, Point to)
                                                       { list.draw(Triangle{center, project(from), project(to), object.color}); });
                }

                return;
            }
        }

        list.submit(object, &transform);
    }

    // These exact geometry types emit synchronously and never invoke user draw callbacks.
    auto RenderTarget::drawShape(const auto& object, const Transform2D& transform) -> void
    {
        if (!isOpen())
        {
            return;
        }

        auto& list = surface_->pending.immediate;

        // Only a draw that can grow the vector needs a strong owner.
        // Select the template explicitly to avoid redispatching to drawShape.
        if (!hasRoom(list, object)) [[unlikely]]
        {
            drawWithState<>(object, transform);
            return;
        }

        // A matching complete prefix already has a validated GPU matrix.
        // The capacity check rules out growth here. The owning fallback above
        // handles partial appends and restores the transform if growth throws.
        if (list.shared_ && list.end_ == std::size(list.triangles_) && *list.shared_ == transform)
        {
            list.draw(object);
            list.end_ = std::size(list.triangles_);
            return;
        }

        if (!detail::IsFinite(transform))
        {
            rejectState(false, ErrorCode::InvalidTransform);
            return;
        }

        if (list.active_ != nullptr || std::empty(list.triangles_))
        {
            list.submit(object, &transform);
            return;
        }

        if (list.shared_)
        {
            list.materialize();
        }

        emitProjected(list, object, transform);
    }

    auto RenderTarget::drawWithState(const Circle& object, const Transform2D& transform) -> void
    {
        drawShape(object, transform);
    }

    auto RenderTarget::drawWithState(const Ellipse& object, const Transform2D& transform) -> void
    {
        drawShape(object, transform);
    }

    auto RenderTarget::drawWithState(const Line& object, const Transform2D& transform) -> void
    {
        drawShape(object, transform);
    }

    auto RenderTarget::drawWithState(const Rectangle& object, const Transform2D& transform) -> void
    {
        drawShape(object, transform);
    }

    auto RenderTarget::drawWithState(const Triangle& object, const Transform2D& transform) -> void
    {
        drawShape(object, transform);
    }

    auto RenderTarget::draw(const RenderList& list) -> void
    {
        if (isOpen())
        {
            const auto& state = currentState();

            if (validate(state, true))
            {
                const auto surface = surface_;
                // Snapshotting the list can grow the stack through a new-handler.
                appendRetained(surface, list, detail::ResolvedState{state});
            }
        }
    }

    auto RenderTarget::appendRetained(const std::shared_ptr<detail::RenderSurface>& surface, const RenderList& list,
                                      const detail::ResolvedState& state) -> void
    {
        // The source getter can close the original surface or move it to another target.
        if (surface->closeRequested)
        {
            return;
        }

        auto snapshot = list.snapshot(state.edges);
        auto views = list.schedule(state);
        surface->pending.append(std::move(snapshot), state.transform, state.clip, std::move(views));
    }

    auto RenderTarget::validate(const detail::ResolvedState& state, bool retained) -> bool
    {
        if (state.clip && !detail::IsFinite(*state.clip))
        {
            rejectState(retained, ErrorCode::InvalidClip);
            return false;
        }

        if (!detail::IsFinite(state.transform))
        {
            rejectState(retained, ErrorCode::InvalidTransform);
            return false;
        }

        if (!detail::IsRecognized(state.blend))
        {
            rejectState(retained, ErrorCode::InvalidBlendMode);
            return false;
        }

        return true;
    }

    auto RenderTarget::rejectState(bool retained, ErrorCode code) -> void
    {
        // Both the message and its deferred error record can allocate.
        const auto surface = surface_;
        auto previous = surface->pending.immediate.error_;
        const auto* message = "Draw transform must be finite";

        if (code == ErrorCode::InvalidClip)
        {
            message = "Viewport edges and mask must be finite";
        }
        else if (code == ErrorCode::InvalidBlendMode)
        {
            message = "Draw blend mode is not recognized";
        }

        surface->pending.immediate.recordError({.code = code, .message = message});

        if (retained)
        {
            // A failed layer allocation leaves the immediate segment in place.
            // Preserve any earlier error, but do not publish this rejection.
            try
            {
                surface->pending.append(nullptr);
            }
            catch (...)
            {
                surface->pending.immediate.error_ = std::move(previous);
                throw;
            }
        }
    }

    auto RenderTarget::draw(const RenderList& list, RenderState state) -> void
    {
        if (isOpen())
        {
            const auto surface = surface_;
            const auto resolved = detail::ResolveState(currentState(), std::move(state));

            if (surface == surface_ && isOpen() && validate(resolved, true))
            {
                appendRetained(surface, list, resolved);
            }
        }
    }
}
