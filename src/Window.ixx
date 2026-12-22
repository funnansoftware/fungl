module;

#include <version>

export module fungl:window;

import std;
import :draw_list;
import :drawable;
import :error;
export import :event_handler;
import :events;
import :graphics;
import :overloaded;
import :render_list;
import :render_list_source;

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
        [[nodiscard]] auto size() const -> std::expected<Size, Error>;

        [[nodiscard]] auto processEvents() -> std::expected<void, Error>;
        auto sendEvent(const Event& e) -> void;

        auto handleEvent(std::nullptr_t) noexcept -> void
        {
            setEventHandler(nullptr);
        }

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

        auto clear(Color color = {}) noexcept -> void;

        auto draw(const Drawable auto& object) -> void
        {
            if (auto list = pendingDrawList())
            {
                list->draw(object);
            }
        }

        auto draw(const RenderList& list) -> void;

        auto draw(const RenderListSource auto& source) -> void
        {
            if (isOpen())
            {
                draw(source.renderList());
            }
        }

        [[nodiscard]] auto display() -> std::expected<void, Error>;

    private:
        friend class Texture;

        struct Context;
        struct Surface;
#ifndef __cpp_lib_move_only_function
        using EventHandler = std::function<std::expected<bool, Error>(const Event&)>;
#else
        using EventHandler = std::move_only_function<std::expected<bool, Error>(const Event&)>;
#endif
        explicit Window(std::shared_ptr<Surface> surface) noexcept;
        auto setEventHandler(EventHandler handler) -> void;
        [[nodiscard]] auto pendingDrawList() noexcept -> std::shared_ptr<DrawList>;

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

        // Event dispatch keeps the surface alive if a handler closes or replaces the window.
        std::shared_ptr<Surface> surface_;
    };
}
