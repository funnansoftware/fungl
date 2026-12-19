export module fungl:window;

import std;
import :events;
import :graphics;

export namespace fungl
{
    class Window
    {
    public:
        Window();
        ~Window();

        // The event registry and redraw callback rely on a stable window address.
        Window(const Window&) = delete;
        Window(Window&&) = delete;
        auto operator=(const Window&) -> Window& = delete;
        auto operator=(Window&&) -> Window& = delete;

        [[nodiscard]] auto isOpen() const noexcept -> bool;
        auto close() noexcept -> void;
        [[nodiscard]] auto getSize() const -> Size;

        auto processEvents() -> void;
        auto sendEvent(const Event& e) -> void;

        template <typename F>
            requires std::invocable<std::decay_t<F>&, EventWindow> || std::same_as<std::decay_t<F>, std::nullptr_t>
        auto handleEvent(F&& f) -> void
        {
#ifdef __EMSCRIPTEN__
            // The SDK's libc++ lacks move_only_function. Only wrap move-only captures.
            using Handler = std::decay_t<F>;
            if constexpr (!std::is_copy_constructible_v<Handler>)
            {
                handlerEventWindow_ = [handler = std::make_shared<Handler>(std::forward<F>(f))](EventWindow e)
                { std::invoke(*handler, std::move(e)); };
            }
            else
#endif
            {
                handlerEventWindow_ = std::forward<F>(f);
            }
        }

        auto clear(Color color = {}) noexcept -> void;
        auto draw(const Triangle& triangle) -> void;
        auto display() -> void;

    private:
        struct Surface;
        auto pollEvents() -> void;

#ifdef __EMSCRIPTEN__
        std::function<void(EventWindow)> handlerEventWindow_;
#else
        std::move_only_function<void(EventWindow)> handlerEventWindow_;
#endif
        std::vector<Event> events_;
        Color clearColor_{};
        std::vector<Triangle> triangles_;
        // Unregister the event watch before destroying the handler and frame state.
        std::unique_ptr<Surface> surface_;
    };
}
