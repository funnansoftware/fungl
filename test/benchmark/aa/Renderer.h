#pragma once

#include "Instrument.h"

namespace aa
{
    enum class Sampling : std::uint8_t
    {
        Single,
        Multisampling,
        Supersampling,
        Smooth
    };

    class Renderer
    {
    public:
        [[nodiscard]] static auto create(fungl::Size size, Geometry geometry, Sampling sampling) -> std::expected<Renderer, fungl::Error>;
        [[nodiscard]] auto draw(std::span<const Stroke> strokes) -> std::expected<void, fungl::Error>;
        [[nodiscard]] auto capture(std::span<const Stroke> strokes) -> std::expected<fungl::Image, fungl::Error>;
        [[nodiscard]] auto output() const -> const fungl::RenderTexture&;

    private:
        Renderer(fungl::RenderTexture target, fungl::Size size);

        fungl::RenderTexture target_;
        fungl::Size size_;
        std::optional<fungl::RenderTexture> large_;
        Geometry geometry_{Geometry::Plain};
        fungl::RenderState state_;
    };
}
