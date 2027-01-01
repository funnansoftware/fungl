export module fungl:update_scope;

import std;
import :error;

export namespace fungl::detail
{
    template <typename T>
    inline constexpr bool UpdateValue =
        std::is_void_v<T> || (std::is_object_v<T> && !std::is_array_v<T> && !std::same_as<T, std::in_place_t> && !std::same_as<T, std::unexpect_t>);

    template <typename E>
    inline constexpr bool UpdateValue<std::unexpected<E>> = false;

    template <typename T, typename E>
    inline constexpr bool UpdateValue<std::expected<T, E>> = std::same_as<E, Error>;

    template <typename F, typename... Args>
    concept UpdateCallback = std::invocable<F, Args...> && UpdateValue<std::remove_cv_t<std::invoke_result_t<F, Args...>>>;

    // One error record per invocation. Neither the owners nor a nested call retain this state.
    class UpdateScope
    {
    public:
        template <typename... Updates, typename F, typename... Owners>
        [[nodiscard]] static auto run(F&& callback, Owners&... owners)
        {
            UpdateScope scope;
            return scope.invoke(std::forward<F>(callback), Updates{owners, scope}...);
        }

        [[nodiscard]] auto failed() const noexcept -> bool
        {
            return error_.has_value();
        }

        // A rejected scope (for example, from a painter) must not invoke the callback.
        auto reject(Error error) -> void
        {
            error_ = std::move(error);
        }

        auto apply(std::source_location where, auto operation)
        {
            using Value = std::invoke_result_t<decltype(operation)>::value_type;

            if (!failed())
            {
                auto result = operation();

                if (result)
                {
                    return *std::move(result);
                }

                // A drawable can itself perform a scoped edit during capture.
                if (!failed())
                {
                    error_ = std::move(result.error());
                    error_->message += std::format(" ({}:{})", where.file_name(), where.line());
                }
            }

            return Value();
        }

    private:
        UpdateScope() = default;

        template <typename T>
        static constexpr bool Checked = false;

        template <typename T>
        static constexpr bool Checked<std::expected<T, Error>> = true;

        // Bind the nonmovable update objects as lvalues for the duration of the callback.
        template <typename F, typename... Updates>
        [[nodiscard]] auto invoke(F&& callback, Updates... updates)
        {
            using Value = std::remove_cv_t<std::invoke_result_t<F, Updates&...>>;
            using Result = std::conditional_t<Checked<Value>, Value, std::expected<Value, Error>>;

            if (!error_)
            {
                if constexpr (std::is_void_v<Value>)
                {
                    std::invoke(std::forward<F>(callback), updates...);

                    if (!error_)
                    {
                        return Result{};
                    }
                }
                else
                {
                    auto value = std::invoke(std::forward<F>(callback), updates...);

                    if (!error_)
                    {
                        return Result{std::move(value)};
                    }
                }
            }

            return Result{std::unexpected{std::move(*error_)}};
        }

        std::optional<Error> error_;
    };
}
