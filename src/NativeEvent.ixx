export module fungl:native_event;

import std;

namespace fungl::detail
{
    struct Context;
}

export namespace fungl
{
    // Borrowed from the event pump for the duration of the fallback callback.
    class NativeEvent
    {
    public:
        ~NativeEvent() = default;
        NativeEvent(const NativeEvent&) = delete;
        NativeEvent(NativeEvent&&) = delete;
        auto operator=(const NativeEvent&) -> NativeEvent& = delete;
        auto operator=(NativeEvent&&) -> NativeEvent& = delete;

        // A different backend can supply a different native event type.
        template <typename T>
            requires std::is_object_v<T>
        [[nodiscard]] auto as() const noexcept -> const T*
        {
            return type_ == typeid(T) ? static_cast<const T*>(data_) : nullptr;
        }

    private:
        friend struct detail::Context;

        template <typename T>
        explicit NativeEvent(const T& event) noexcept : type_{typeid(T)}, data_{std::addressof(event)}
        {
        }

        const std::type_info& type_;
        const void* data_;
    };
}
