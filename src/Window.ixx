export module fungl:window;

import std;
import :draw_list;
import :drawable;
import :error;
import :events;
import :graphics;

export namespace fungl
{
    class Window
    {
    public:
        [[nodiscard]] static auto create() -> std::expected<Window, Error>;

        ~Window() = default;
        Window(const Window&) = delete;
        Window(Window&&) noexcept = default;
        auto operator=(const Window&) -> Window& = delete;
        auto operator=(Window&&) noexcept -> Window& = default;

        [[nodiscard]] auto isOpen() const noexcept -> bool;
        auto close() noexcept -> void;
        [[nodiscard]] auto getSize() const -> std::expected<Size, Error>;

        [[nodiscard]] auto processEvents() -> std::expected<void, Error>;
        auto sendEvent(const Event& e) -> void;

        auto handleEvent(std::nullptr_t) noexcept -> void
        {
            setEventHandler(nullptr);
        }

        template <typename F>
            requires std::invocable<std::decay_t<F>&, EventWindow>
                     && (std::is_void_v<std::invoke_result_t<std::decay_t<F>&, EventWindow>>
                         || std::is_invocable_r_v<std::expected<void, Error>, std::decay_t<F>&, EventWindow>)
        auto handleEvent(F&& f) -> void
        {
            using Handler = std::decay_t<F>;

            if constexpr (std::is_void_v<std::invoke_result_t<Handler&, EventWindow>>)
            {
                // Preserve nullable handlers before adapting void to a successful result.
                if constexpr (std::is_pointer_v<std::remove_cvref_t<F>> || requires { f.operator bool(); })
                {
                    if (!f)
                    {
                        return handleEvent(nullptr);
                    }
                }

                handleEvent(
                    [handler = std::forward<F>(f)](EventWindow e) mutable -> std::expected<void, Error>
                    {
                        std::invoke(handler, std::move(e));
                        return {};
                    });
            }
#ifdef __EMSCRIPTEN__
            // The SDK's libc++ lacks move_only_function. Only wrap move-only captures.
            else if constexpr (!std::is_copy_constructible_v<Handler>)
            {
                setEventHandler([handler = std::make_shared<Handler>(std::forward<F>(f))](EventWindow e)
                                { return std::invoke(*handler, std::move(e)); });
            }
#endif
            else
            {
                setEventHandler(std::forward<F>(f));
            }
        }

        auto clear(Color color = {}) noexcept -> void;

        auto draw(const Drawable auto& object) -> void
        {
            if (auto list = pendingDrawList())
            {
                list->draw(object);
            }
        }

        [[nodiscard]] auto display() -> std::expected<void, Error>;

    private:
        struct Context;
        struct Surface;
#ifdef __EMSCRIPTEN__
        using EventHandler = std::function<std::expected<void, Error>(EventWindow)>;
#else
        using EventHandler = std::move_only_function<std::expected<void, Error>(EventWindow)>;
#endif
        explicit Window(std::shared_ptr<Surface> surface) noexcept;
        auto setEventHandler(EventHandler handler) noexcept -> void;
        [[nodiscard]] auto pendingDrawList() noexcept -> std::shared_ptr<DrawList>;

        // Event dispatch keeps the surface alive if a handler closes or replaces the window.
        std::shared_ptr<Surface> surface_;
    };
}
