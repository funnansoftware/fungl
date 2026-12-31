module fungl;

import std;
import :camera;
import :clip_rect;
import :point;
import :render_state;
import :resolved_state;
import :size;
import :transform_2d;
import :viewport;

namespace fungl::detail
{
    namespace
    {
        [[nodiscard]] auto CameraTransform(const Camera& pose, Size extent) noexcept -> Transform2D
        {
            const Point center{.x = static_cast<float>(extent.width) * 0.5F, .y = static_cast<float>(extent.height) * 0.5F};
            const auto eye = pose.position.value_or(center);

            // Keep an invalid view replaceable until a draw actually uses it.
            if (!(pose.zoom > 0) || !std::isfinite(pose.zoom) || !std::isfinite(pose.rotation) || !std::isfinite(eye.x) || !std::isfinite(eye.y))
            {
                return {.xx = std::numeric_limits<float>::quiet_NaN()};
            }

            if (pose.rotation == 0)
            {
                return {.xx = pose.zoom, .yy = pose.zoom, .tx = center.x - (pose.zoom * eye.x), .ty = center.y - (pose.zoom * eye.y)};
            }

            return Transform2D::translation(center) * Transform2D::rotation(-pose.rotation) * Transform2D::scaling(pose.zoom, pose.zoom)
                   * Transform2D::translation({.x = -eye.x, .y = -eye.y});
        }

        auto EnterViewport(ResolvedState& state, const Viewport& pane) -> void
        {
            state.x += pane.position.x;
            state.y += pane.position.y;
            state.extent = pane.size;
            state.view = {};
            state.model = {};
            const ClipRect bounds{.left = state.x, .top = state.y, .right = state.x + pane.size.width, .bottom = state.y + pane.size.height};

            // The root is clipped at presentation so a responsive replay can reveal more of a pane.
            if (!state.clip || !IsFinite(bounds))
            {
                state.clip = bounds;
            }
            else if (IsFinite(*state.clip))
            {
                auto& clip = *state.clip;
                clip.left = std::max(clip.left, bounds.left);
                clip.top = std::max(clip.top, bounds.top);
                clip.right = std::min(clip.right, bounds.right);
                clip.bottom = std::min(clip.bottom, bounds.bottom);
            }

            if (pane.mask)
            {
                auto& clip = *state.clip;

                if (!pane.mask->finite())
                {
                    // Preserve the invalid clip through child scopes until validation.
                    clip.left = std::numeric_limits<double>::quiet_NaN();
                }
                else if (pane.mask->radius <= 0)
                {
                    clip.right = clip.left;
                }
                else
                {
                    clip.mask = std::make_shared<const ClipRect::Mask>(ClipRect::Mask{
                        .x = state.x + pane.mask->center.x, .y = state.y + pane.mask->center.y, .radius = pane.mask->radius, .parent = clip.mask});
                }
            }
        }
    }

    auto ResolveState(const ResolvedState& parent, RenderState local) -> ResolvedState
    {
        auto result = parent;

        if (local.shader)
        {
            result.shader = std::move(*local.shader);
        }

        if (local.blend)
        {
            result.blend = *local.blend;
        }

        result.edges = local.edges.value_or(parent.edges);

        if (local.viewport)
        {
            EnterViewport(result, *local.viewport);
        }

        if (local.camera)
        {
            result.view = CameraTransform(*local.camera, result.extent);
        }

        if (local.transform != Transform2D{})
        {
            result.model = result.model == Transform2D{} ? local.transform : result.model * local.transform;
        }
        else if (!local.viewport && !local.camera)
        {
            return result;
        }

        result.transform = result.model == Transform2D{} ? result.view : result.view * result.model;
        result.transform.tx += static_cast<float>(result.x);
        result.transform.ty += static_cast<float>(result.y);
        return result;
    }
}
