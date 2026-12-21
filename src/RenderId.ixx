export module fungl:render_id;

import std;

export namespace fungl
{
    class RenderId
    {
    public:
        RenderId() noexcept = default;
        [[nodiscard]] auto operator==(const RenderId&) const noexcept -> bool = default;

    private:
        friend class RenderList;

        explicit RenderId(std::uint64_t value) noexcept : value_{value}
        {
        }

        std::uint64_t value_{};
    };
}
