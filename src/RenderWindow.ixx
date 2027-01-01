module;

#include <version>

export module fungl:render_window;

import std;
import :cursor_shape;
import :display;
import :error;
export import :event_handler;
import :events;
import :gamepad_dead_zones;
import :gamepad_info;
import :gamepad_rumble;
import :image;
import :input_state;
import :native_event;
import :overloaded;
import :point;
import :present_mode;
import :render_target;
import :size;
import :viewport;
import :window_options;

namespace fungl::detail
{
    struct Context;
}

export namespace fungl
{
    class RenderWindow final : public RenderTarget
    {
    public:
        [[nodiscard]] static auto create() -> std::expected<RenderWindow, Error>;
        [[nodiscard]] static auto create(WindowOptions options) -> std::expected<RenderWindow, Error>;

        ~RenderWindow() override = default;
        RenderWindow(const RenderWindow&) = delete;
        RenderWindow(RenderWindow&&) noexcept = default;
        auto operator=(const RenderWindow&) -> RenderWindow& = delete;
        auto operator=(RenderWindow&&) noexcept -> RenderWindow& = default;

        using RenderTarget::isOpen;
        auto close() noexcept -> void;
#ifdef __ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__
        // Borrow the NSWindow on the main thread until close. Null for a closed window.
        [[nodiscard]] auto cocoaWindow() const noexcept -> void*;
#endif
        [[nodiscard]] auto size() const -> std::expected<Size, Error> override;
        // Pixels per window unit. Zero for a closed window.
        [[nodiscard]] auto pixelDensity() const -> std::expected<float, Error>;
        // The pixel density times the user's display scaling, for sizing content. Zero for a closed window.
        [[nodiscard]] auto displayScale() const -> std::expected<float, Error>;
        // The area clear of notches, rounded corners and system bars, in window units. Empty for a closed window.
        [[nodiscard]] auto safeArea() const -> std::expected<Viewport, Error>;

        // The primary display comes first. Re-query after display configuration changes.
        [[nodiscard]] static auto displays() -> std::expected<std::vector<Display>, Error>;
        [[nodiscard]] auto displayId() const -> std::expected<std::uint32_t, Error>;
        [[nodiscard]] auto position() const -> std::expected<Point, Error>;
        [[nodiscard]] auto minimumSize() const -> std::expected<Size, Error>;
        [[nodiscard]] auto maximumSize() const -> std::expected<Size, Error>;
        [[nodiscard]] auto hasFocus() const noexcept -> bool;
        [[nodiscard]] auto isVisible() const noexcept -> bool;
        [[nodiscard]] auto isFullscreen() const noexcept -> bool;
        [[nodiscard]] auto isMinimized() const noexcept -> bool;
        [[nodiscard]] auto isMaximized() const noexcept -> bool;

        // A window manager can delay, modify or decline a request. Queries report observed state.
        [[nodiscard]] auto setPosition(Point position) -> std::expected<void, Error>;
        [[nodiscard]] auto setSize(Size size) -> std::expected<void, Error>;
        [[nodiscard]] auto setMinimumSize(Size size) -> std::expected<void, Error>;
        [[nodiscard]] auto setMaximumSize(Size size) -> std::expected<void, Error>;
        [[nodiscard]] auto setIcon(const Image& icon) -> std::expected<void, Error>;
        [[nodiscard]] auto show() -> std::expected<void, Error>;
        [[nodiscard]] auto hide() -> std::expected<void, Error>;
        [[nodiscard]] auto raise() -> std::expected<void, Error>;
        [[nodiscard]] auto minimize() -> std::expected<void, Error>;
        [[nodiscard]] auto maximize() -> std::expected<void, Error>;
        [[nodiscard]] auto restore() -> std::expected<void, Error>;
        [[nodiscard]] auto setTitle(std::string_view title) -> std::expected<void, Error>;
        [[nodiscard]] auto setFullscreen(bool fullscreen) -> std::expected<void, Error>;
        // False for a closed window or a value outside PresentMode.
        [[nodiscard]] auto supportsPresentMode(PresentMode mode) const noexcept -> bool;
        // An unsupported mode reports an error and keeps the current mode.
        [[nodiscard]] auto setPresentMode(PresentMode mode) -> std::expected<void, Error>;
        // Shape and visibility are shared across the application's windows. Hotspots are in image pixels.
        [[nodiscard]] auto setCursor(CursorShape shape) const -> std::expected<void, Error>;
        [[nodiscard]] auto setCursor(const Image& image, Point hotspot) const -> std::expected<void, Error>;
        [[nodiscard]] auto setCursorVisible(bool visible) const -> std::expected<void, Error>;
        // Explicit capture tracks a drag outside the focused window. The last release ends it.
        [[nodiscard]] auto setMouseCaptured(bool enabled) -> std::expected<void, Error>;
        [[nodiscard]] auto isMouseCaptured() const noexcept -> bool;
        // Hides the cursor and reports unbounded motion through EventMouse::delta.
        [[nodiscard]] auto setRelativeMouse(bool enabled) -> std::expected<void, Error>;
        // Starts or stops text input and the on-screen keyboard. Stopping also clears the input area.
        [[nodiscard]] auto setTextInput(bool enabled) -> std::expected<void, Error>;
        // Suggest a location for IME candidates in window units. The cursor is an x offset from the left edge.
        // Positions round to the nearest unit. Pass std::nullopt to clear the suggestion.
        [[nodiscard]] auto setTextInputArea(std::optional<Viewport> area, int cursor = 0) -> std::expected<void, Error>;

        [[nodiscard]] auto getClipboardText() const -> std::expected<std::string, Error>;
        [[nodiscard]] auto setClipboardText(std::string_view text) const -> std::expected<void, Error>;

        [[nodiscard]] auto processEvents() -> std::expected<void, Error>;
        // Wait for activity on the shared queue, then dispatch this window's pending events.
        // False on timeout or a closed window. A nonpositive timeout polls without blocking.
        [[nodiscard]] auto waitEvents(std::optional<std::chrono::milliseconds> timeout = std::nullopt) -> std::expected<bool, Error>;
        // May be called from any thread. No window reference or user event is needed.
        [[nodiscard]] static auto wakeEventLoop() -> std::expected<void, Error>;
        auto sendEvent(const Event& e) -> void;
        // Updated before each event handler. Presses and releases last until the next poll or wait.
        [[nodiscard]] auto input() const noexcept -> const InputState&;
        // Query the live device. A disconnected ID or closed window returns GamepadNotConnected.
        [[nodiscard]] auto gamepadInfo(std::uint32_t device) const -> std::expected<GamepadInfo, Error>;
        // Replace the shared device's current rumble. Pass {} to stop it.
        [[nodiscard]] auto gamepadRumble(std::uint32_t device, GamepadRumble rumble) const -> std::expected<void, Error>;
        // Set defaults or override one device. Events keep their original values.
        [[nodiscard]] auto setGamepadDeadZones(GamepadDeadZones zones) -> std::expected<void, Error>;
        [[nodiscard]] auto setGamepadDeadZones(std::uint32_t device, GamepadDeadZones zones) -> std::expected<void, Error>;
        auto clearGamepadDeadZones(std::uint32_t device) noexcept -> void;

        // One fallback for the shared pump, owned by this window.
        auto setUnhandledEventHandler(std::nullptr_t) -> void;

        template <typename F>
            requires std::invocable<F&, const NativeEvent&>
                     && (std::is_void_v<std::invoke_result_t<F&, const NativeEvent&>>
                         || std::is_invocable_r_v<std::expected<void, Error>, F&, const NativeEvent&>)
        auto setUnhandledEventHandler(F handler) -> void
        {
            if (!isOpen() || detail::IsEmptyHandler(handler))
            {
                setUnhandledEventHandler(nullptr);
                return;
            }

#ifndef __cpp_lib_move_only_function
            // Only the std::function fallback needs a copyable target.
            if constexpr (!std::is_copy_constructible_v<F>)
            {
                auto callback = std::make_shared<F>(std::move(handler));
                setUnhandledEventHandler([callback = std::move(callback)](const NativeEvent& event) { return std::invoke(*callback, event); });
            }
            else
#endif
            {
                installUnhandledEventHandler(
                    [callback = std::move_if_noexcept(handler)](const NativeEvent& event) mutable -> std::expected<void, Error>
                    {
                        if constexpr (std::is_void_v<std::invoke_result_t<F&, const NativeEvent&>>)
                        {
                            std::invoke(callback, event);
                            return {};
                        }
                        else
                        {
                            return std::invoke(callback, event);
                        }
                    });
            }
        }

        auto handleEvent(std::nullptr_t) noexcept -> void;

        template <detail::EventHandler F>
        auto handleEvent(F&& f) -> void
        {
            if (detail::IsEmptyHandler(f))
            {
                handleEvent(nullptr);
                return;
            }

            installEventHandler(std::forward<F>(f));
        }

        template <typename... F>
            requires detail::EventHandlerSet<F...>
        auto handleEvent(F&&... handlers) -> void
        {
            // Check each callback before combining potentially ambiguous bool conversions.
            if ((detail::IsEmptyHandler(handlers) || ...))
            {
                handleEvent(nullptr);
                return;
            }

            installEventHandler(Overloaded<std::decay_t<F>...>{std::forward<F>(handlers)...});
        }

        [[nodiscard]] auto display() -> std::expected<void, Error> override;
        // With enableScreenshots, wait for an opaque copy of the last presented frame at its original pixel size.
        [[nodiscard]] auto capture() const -> std::expected<Image, Error>;

    private:
        friend struct detail::Context;
        friend struct detail::WindowTestAccess;

        struct Surface;
        [[nodiscard]] auto windowSurface() const noexcept -> std::shared_ptr<Surface>;
        [[nodiscard]] auto dispatchEvents(const std::shared_ptr<Surface>& surface) -> std::expected<void, Error>;

#ifndef __cpp_lib_move_only_function
        using EventHandler = std::function<std::expected<bool, Error>(const Event&)>;
        using UnhandledEventHandler = std::function<std::expected<void, Error>(const NativeEvent&)>;
#else
        using EventHandler = std::move_only_function<std::expected<bool, Error>(const Event&)>;
        using UnhandledEventHandler = std::move_only_function<std::expected<void, Error>(const NativeEvent&)>;
#endif
        explicit RenderWindow(std::shared_ptr<Surface> surface) noexcept;
        [[nodiscard]] auto configure(const WindowOptions& options) -> std::expected<void, Error>;
        auto setEventHandler(EventHandler handler) -> void;
        auto installUnhandledEventHandler(UnhandledEventHandler handler) -> void;

        template <detail::EventHandler F>
        auto installEventHandler(F&& f) -> void
        {
            using Handler = std::decay_t<F>;

#ifndef __cpp_lib_move_only_function
            // std::function needs a copyable target. Only wrap move-only captures.
            if constexpr (!std::is_copy_constructible_v<Handler>)
            {
                auto handler = std::make_shared<Handler>(std::forward<F>(f));
                setEventHandler([handler = std::move(handler)](const Event& event) { return detail::InvokeHandler(*handler, event); });
            }
            else
#endif
            {
                // An lvalue handler may be copyable even when it explicitly deletes its move constructor.
                struct Adapter
                {
                    Handler handler;

                    [[nodiscard]] auto operator()(const Event& event) -> std::expected<bool, Error>
                    {
                        return detail::InvokeHandler(handler, event);
                    }
                };

                setEventHandler(Adapter{.handler = std::forward<F>(f)});
            }
        }
    };
}
