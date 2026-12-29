export module fungl:window;

export import :render_window;

export namespace fungl
{
    // Preserve the original window API for existing applications.
    using Window = RenderWindow;
}
