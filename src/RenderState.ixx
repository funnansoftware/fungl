export module fungl:render_state;

export import :transform_2d;

export namespace fungl
{
    struct RenderState
    {
        Transform2D transform{};
    };
}
