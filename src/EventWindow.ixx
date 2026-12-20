export module fungl:event_window;

export namespace fungl
{
    struct EventWindow
    {
        enum class Type
        {
            Unknown,
            Closed,
            Resized,
            Focused,
            LostFocus,
            RedrawRequested
        };

        Type type{Type::Unknown};
    };
}
