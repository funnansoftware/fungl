export module fungl:display;

import std;
import :display_mode;
import :viewport;

export namespace fungl
{
    // A snapshot. Refresh it after display changes. IDs are not persistent.
    struct Display
    {
        std::uint32_t id{};
        std::string name;
        Viewport bounds{};
        Viewport workArea{};
        float contentScale{};
        DisplayMode desktopMode{};
        DisplayMode currentMode{};
        std::vector<DisplayMode> modes;

        // Fit a saved client rectangle into this display's usable desktop area.
        [[nodiscard]] auto fit(Viewport saved) const noexcept -> Viewport;
    };
}
