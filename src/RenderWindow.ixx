module;

#include <version>

export module fungl:render_window;

import std;
import :error;
export import :event_handler;
import :events;
import :overloaded;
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
        [[nodiscard]] auto size() const -> std::expected<Size, Error> override;
        // Pixels per window unit. Zero for a closed window.
        [[nodiscard]] auto pixelDensity() const -> std::expected<float, Error>;
        // The pixel density times the user's display scaling, for sizing content. Zero for a closed window.
        [[nodiscard]] auto displayScale() const -> std::expected<float, Error>;
        // The area clear of notches, rounded corners and system bars, in window units. Empty for a closed window.
        [[nodiscard]] auto safeArea() const -> std::expected<Viewport, Error>;

        [[nodiscard]] auto setTitle(std::string_view title) -> std::expected<void, Error>;
        [[nodiscard]] auto setFullscreen(bool fullscreen) -> std::expected<void, Error>;
        // False for a closed window or a value outside PresentMode.
        [[nodiscard]] auto supportsPresentMode(PresentMode mode) const noexcept -> bool;
        // An unsupported mode reports an error and keeps the current mode.
        [[nodiscard]] auto setPresentMode(PresentMode mode) -> std::expected<void, Error>;
        // SDL shares one cursor across the application's windows.
        [[nodiscard]] auto setCursorVisible(bool visible) const -> std::expected<void, Error>;
        // Hides the cursor and reports unbounded motion through EventMouse::delta.
        [[nodiscard]] auto setRelativeMouse(bool enabled) -> std::expected<void, Error>;
        // Starts or stops EventText delivery. On touch devices this shows or hides the on-screen keyboard.
        [[nodiscard]] auto setTextInput(bool enabled) -> std::expected<void, Error>;

        [[nodiscard]] auto getClipboardText() const -> std::expected<std::string, Error>;
        [[nodiscard]] auto setClipboardText(std::string_view text) const -> std::expected<void, Error>;

        [[nodiscard]] auto processEvents() -> std::expected<void, Error>;
        auto sendEvent(const Event& e) -> void;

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

    private:
        friend struct detail::Context;
        friend struct detail::WindowTestAccess;

        struct Surface;
        [[nodiscard]] auto windowSurface() const noexcept -> std::shared_ptr<Surface>;

#ifndef __cpp_lib_move_only_function
        using EventHandler = std::function<std::expected<bool, Error>(const Event&)>;
#else
        using EventHandler = std::move_only_function<std::expected<bool, Error>(const Event&)>;
#endif
        explicit RenderWindow(std::shared_ptr<Surface> surface) noexcept;
        auto setEventHandler(EventHandler handler) -> void;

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
