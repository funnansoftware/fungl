export module fungl:window_options;

import std;
import :size;

export namespace fungl
{
    struct WindowOptions
    {
        // Fit and center a fixed layout. Unset keeps one logical unit per window unit.
        std::optional<Size> logicalSize = std::nullopt;
    };
}
