export module fungl.ui:input_suspension;

import std;

export extern "C++" namespace fungl::ui
{
    class [[nodiscard]] InputSuspension
    {
    public:
        ~InputSuspension() noexcept;
        InputSuspension(const InputSuspension&) = delete;
        InputSuspension(InputSuspension&& other) noexcept;
        auto operator=(const InputSuspension&) -> InputSuspension& = delete;
        auto operator=(InputSuspension&&) -> InputSuspension& = delete;

    private:
        friend class Controls;

        explicit InputSuspension(std::size_t* count) noexcept : count_{count}
        {
        }

        std::size_t* count_{};
    };
}
