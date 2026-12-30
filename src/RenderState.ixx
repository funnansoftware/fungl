export module fungl:render_state;

import std;
export import :blend_mode;
export import :camera;
export import :edge_mode;
export import :shader_binding;
export import :transform_2d;
export import :viewport;

export namespace fungl
{
    struct RenderState
    {
        Transform2D transform{};
        // A viewport starts a new coordinate system for both the camera and object placement.
        std::optional<Viewport> viewport = std::nullopt;
        std::optional<Camera> camera = std::nullopt;
        std::optional<ShaderBinding> shader = std::nullopt;
        std::optional<BlendMode> blend = std::nullopt;
        std::optional<EdgeMode> edges = std::nullopt;
    };
}
