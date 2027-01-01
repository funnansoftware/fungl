export module fungl:window_options;

import std;
export import :enum_flags;
import :gamepad_dead_zones;
import :image;
import :point;
import :size;
export import :window_flags;

namespace fungl::detail
{
    inline constexpr Size DefaultWindowSize{.width = 1280, .height = 720};
}

export namespace fungl
{
    struct WindowOptions
    {
        std::string title{"fungl"};
        // Initial size in window units.
        Size size{detail::DefaultWindowSize};
        // Fit and center a fixed layout. Unset keeps one logical unit per window unit.
        std::optional<Size> logicalSize = std::nullopt;
        // Setting this replaces the default, so include Resizable to keep it.
        EnumFlags<WindowFlags> flags{WindowFlags::Resizable};
        GamepadDeadZones gamepadDeadZones{};
        // Restore reported keys, mouse buttons and gamepad controls before a native Focused callback, without presses.
        bool restoreHeldInput{};
        // Keep the last presented frame on the GPU for RenderWindow::capture().
        bool enableScreenshots{};
        // Desktop coordinates. Leave unset for the platform's default placement.
        std::optional<Point> position = std::nullopt;
        // Zero removes a limit on that axis.
        Size minimumSize{};
        Size maximumSize{};
        std::optional<Image> icon = std::nullopt;
    };
}
