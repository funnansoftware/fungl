#pragma once

#include "Geometry.h"

namespace paths
{
    inline constexpr auto PerPanel = 24UZ;
    inline constexpr auto Count = 2 * PerPanel;
    inline constexpr auto Phases = 16UZ;
    using Frame = std::array<Contact, Count>;

    struct Inputs
    {
        Frame moved;
        Frame changed;
    };

    [[nodiscard]] auto MakeInputs(fungl::Size size, std::size_t phase) -> Inputs;

    enum class Update : std::uint8_t
    {
        Replay,
        Transform,
        Reposition,
        Sparse,
        Rebuild,
        Prepared
    };

    struct Scenario
    {
        Method left;
        Method right;
        Update update;
    };

    class Workload
    {
    public:
        [[nodiscard]] static auto create(Scenario scenario, std::span<const Inputs> inputs) -> std::expected<Workload, fungl::Error>;
        [[nodiscard]] auto edit(const Inputs& input, std::size_t phase) -> std::expected<void, fungl::Error>;
        auto draw(fungl::RenderTexture& target) const -> void;

    private:
        explicit Workload(Scenario scenario);
        [[nodiscard]] auto method(std::size_t index) const noexcept -> Method;

        Scenario scenario_;
        fungl::RenderList list_;
        std::array<fungl::RenderId, Count> ids_;
        std::array<fungl::Point, Count> origins_;
        std::vector<Glyph> prepared_;
    };
}
