#include <cstddef>

#ifdef __EMSCRIPTEN__
#include "coverageWgsl.h"
#elifdef __APPLE__
#include "coverageMsl.h"
#else
#include "coverageDxil.h"
#include "coverageSpirv.h"
#endif

#include "Renderer.h"

namespace aa
{
    namespace
    {
        [[nodiscard]] auto Coverage(const fungl::RenderTarget& target) -> std::expected<fungl::ShaderBinding, fungl::Error>
        {
            fungl::Shader::Description description;
#ifdef __EMSCRIPTEN__
            description.fill.wgsl = coverageWgsl;
#elifdef __APPLE__
            description.fill.msl = coverageMsl;
#else
            description.fill.spirv = coverageSpirv;
            description.fill.dxil = coverageDxil;
#endif
            description.fill.entryPoint = "fragmentMain";
            return fungl::Shader::create(target, description).and_then([](const auto& shader) { return shader.bind(); });
        }
    }

    Renderer::Renderer(fungl::RenderTexture target, fungl::Size size) : target_{std::move(target)}, size_{size}
    {
    }

    auto Renderer::create(fungl::Size size, Geometry geometry, Sampling sampling) -> std::expected<Renderer, fungl::Error>
    {
        if (sampling != Sampling::Single && (geometry == Geometry::Analytic || geometry == Geometry::Fringe))
        {
            return std::unexpected{fungl::Error{.code = fungl::ErrorCode::InvalidOperation, .message = "Coverage is defined at native resolution"}};
        }

        auto target = sampling == Sampling::Multisampling ? fungl::RenderTexture::createMultisampled(size) : fungl::RenderTexture::create(size);

        if (!target)
        {
            return std::unexpected{std::move(target.error())};
        }

        Renderer renderer{std::move(*target), size};
        renderer.geometry_ = geometry;

        if (sampling == Sampling::Supersampling)
        {
            auto large = fungl::RenderTexture::create({.width = size.width * 2, .height = size.height * 2}, {.filter = fungl::TextureFilter::Linear});

            if (!large)
            {
                return std::unexpected{std::move(large.error())};
            }

            renderer.large_ = std::move(*large);
            renderer.state_.transform = fungl::Transform2D::scaling(2, 2);
        }
        else if (sampling == Sampling::Smooth)
        {
            renderer.state_.edges = fungl::EdgeMode::Smooth;
        }
        else if (geometry == Geometry::Analytic)
        {
            auto coverage = Coverage(renderer.target_);

            if (!coverage)
            {
                return std::unexpected{std::move(coverage.error())};
            }

            renderer.state_.shader = std::move(*coverage);
        }

        return renderer;
    }

    auto Renderer::draw(std::span<const Stroke> strokes) -> std::expected<void, fungl::Error>
    {
        auto& surface = large_ ? *large_ : target_;
        surface.clear();
        surface.draw(Instrument{.strokes = strokes, .geometry = geometry_}, state_);

        if (large_)
        {
            if (auto displayed = large_->display(); !displayed)
            {
                return displayed;
            }

            // Each output pixel center falls between four source texels. Bilinear filtering averages the 2x2 square.
            target_.clear();
            target_.draw(fungl::Sprite{.texture = large_->texture(), .size = size_});
        }

        return target_.display();
    }

    auto Renderer::capture(std::span<const Stroke> strokes) -> std::expected<fungl::Image, fungl::Error>
    {
        return draw(strokes).and_then([&] { return target_.capture(); });
    }

    auto Renderer::output() const -> const fungl::RenderTexture&
    {
        return target_;
    }
}
