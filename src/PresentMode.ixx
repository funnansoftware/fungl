export module fungl:present_mode;

import std;

export namespace fungl
{
    // How a finished frame reaches the screen.
    enum class PresentMode : std::uint8_t
    {
        // Waits for the display refresh. Always supported.
        VSync,
        // Presents at once. Lowest latency, and can tear.
        Immediate,
        // Waits for the display refresh and replaces a pending frame with the newest.
        Mailbox
    };
}
