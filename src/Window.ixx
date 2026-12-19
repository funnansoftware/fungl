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

        [[nodiscard]] auto isOpen() const -> bool;
        auto close() -> void;
        [[nodiscard]] auto getSize() const -> Size;

        auto processEvents() -> void;
        auto sendEvent(const Event& e) -> void;

        auto handleEvent(auto&& f) -> void
        {
#ifdef __EMSCRIPTEN__
            // The SDK's libc++ lacks move_only_function. Only wrap move-only captures.
            using Handler = std::decay_t<decltype(f)>;
            if constexpr (!std::is_copy_constructible_v<Handler>)
            {
                auto handler = std::make_shared<Handler>(std::forward<decltype(f)>(f));
                handlerEventWindow_ = [handler](EventWindow e) { std::invoke(*handler, std::move(e)); };
            }
            else
#endif
            {
                handlerEventWindow_ = std::forward<decltype(f)>(f);
            }
        }

        auto clear(Color color = {}) -> void;
        auto draw(const Triangle& triangle) -> void;
        auto display() -> void;

    private:
        struct Surface;
        std::unique_ptr<Surface> surface_;
#ifdef __EMSCRIPTEN__
        std::function<void(EventWindow)> handlerEventWindow_;
#else
        std::move_only_function<void(EventWindow)> handlerEventWindow_;
#endif
        std::vector<Event> events_;
        Color clearColor_;
        std::vector<Triangle> triangles_;
    };
}
