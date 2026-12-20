export module fungl:event_handler;

import std;
import :error;
import :events;

namespace fungl::detail
{
    // A handler may cover any subset of the event types. Check every overload it provides.
    template <typename F>
    concept EventHandler = []<typename... T>(const std::variant<T...>&)
    {
        using Handler = std::decay_t<F>&;
        constexpr auto valid = []<typename E>()
        {
            if constexpr (std::invocable<Handler, E>)
            {
                return std::is_void_v<std::invoke_result_t<Handler, E>> || std::is_invocable_r_v<std::expected<void, Error>, Handler, E>;
            }

            return true;
        };

        return (std::invocable<Handler, T> || ...) && (valid.template operator()<T>() && ...);
    }(Event{});

    // False leaves the event to the default window behavior.
    template <EventHandler F>
    [[nodiscard]] extern auto InvokeHandler(F& handler, const Event& event) -> std::expected<bool, Error>
    {
        return std::visit(
            [&handler]<typename T>(T value) -> std::expected<bool, Error>
            {
                if constexpr (!std::invocable<F&, T>)
                {
                    return false;
                }
                else if constexpr (std::is_void_v<std::invoke_result_t<F&, T>>)
                {
                    std::invoke(handler, std::move(value));
                    return true;
                }
                else
                {
                    std::expected<void, Error> result = std::invoke(handler, std::move(value));

                    if (!result)
                    {
                        return std::unexpected{std::move(result.error())};
                    }

                    return true;
                }
            },
            event);
    }
}
