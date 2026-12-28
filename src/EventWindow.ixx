export module fungl:event_window;

import std;

export namespace fungl
{
    struct EventWindow
    {
        enum class Type : std::uint8_t
        {
            Unknown,
            Closed,
            Resized,
            Focused,
            LostFocus,
            RedrawRequested,
            Minimized,
            Maximized,
            // Back from minimized or maximized.
            Restored,
            Shown,
            Hidden,
            EnteredFullscreen,
            LeftFullscreen,
            // displayScale() changed. pixelDensity() may have changed with it.
            ScaleChanged,
            // safeArea() changed.
            SafeAreaChanged
        };

        Type type{Type::Unknown};
    };
}
