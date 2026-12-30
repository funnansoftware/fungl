module;

#include <SDL3/SDL.h>

module fungl;

import std;
import :context;
import :image;
import :pixel;
import :render_surface;
import :renderer;
import :sdl_error;
import :shader_program;
import :texture_download;
import :texture_resource;
import :texture_upload;

namespace fungl
{
    namespace
    {
        constexpr int MaxChannel = std::numeric_limits<std::uint8_t>::max();

        auto Unpremultiply(Pixel& pixel) noexcept -> void
        {
            if (pixel.a == MaxChannel)
            {
                return;
            }

            if (pixel.a == 0)
            {
                pixel = {.a = 0};
                return;
            }

            // Round to the nearest byte. Additive drawing can leave a channel brighter than alpha.
            const auto straight = [alpha = pixel.a](std::uint8_t channel)
            {
                const int value = ((channel * MaxChannel) + (alpha / 2)) / alpha;
                return static_cast<std::uint8_t>(std::min(value, MaxChannel));
            };

            pixel.r = straight(pixel.r);
            pixel.g = straight(pixel.g);
            pixel.b = straight(pixel.b);
        }
    }

    RenderTexture::RenderTexture(std::shared_ptr<detail::RenderSurface> surface, Texture texture) noexcept
        : RenderTarget{std::move(surface)}, texture_{std::move(texture)}
    {
    }

    auto RenderTexture::create(Size size, TextureOptions options) -> std::expected<RenderTexture, Error>
    {
        return createTarget(size, options, false);
    }

    auto RenderTexture::createMultisampled(Size size, TextureOptions options) -> std::expected<RenderTexture, Error>
    {
        return createTarget(size, options, true);
    }

    auto RenderTexture::createTarget(Size size, TextureOptions options, bool multisampled) -> std::expected<RenderTexture, Error>
    {
        constexpr auto code = ErrorCode::TextureCreationFailed;

        if (auto valid = detail::ValidateTextureSize(size, code); !valid)
        {
            return std::unexpected{std::move(valid.error())};
        }

        if (auto valid = detail::ValidateTextureOptions(options); !valid)
        {
            return std::unexpected{std::move(valid.error())};
        }

        auto context = detail::Context::acquire();

        if (!context)
        {
            return std::unexpected{std::move(context.error())};
        }

        std::shared_ptr<SDL_GPUDevice> device{*context, (*context)->device.get()};
        const detail::ShaderTarget target{.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                                          .samples = multisampled ? SDL_GPU_SAMPLECOUNT_4 : SDL_GPU_SAMPLECOUNT_1};
        detail::GPUTexture multisample;

        if (multisampled)
        {
            if (!SDL_GPUTextureSupportsSampleCount(device.get(), target.format, target.samples))
            {
                return std::unexpected{Error{.code = ErrorCode::MultisamplingUnsupported, .message = "This GPU does not support 4x MSAA for RGBA8"}};
            }

            auto attachment = detail::CreateColorTarget(device.get(), target.format, size, code, target.samples);

            if (!attachment)
            {
                return std::unexpected{std::move(attachment.error())};
            }

            multisample = std::move(*attachment);
        }

        // The published texture stays single-sampled, including for captures and sprites.
        auto texture = detail::CreateColorTarget(device.get(), target.format, size, code);

        if (!texture)
        {
            return std::unexpected{std::move(texture.error())};
        }

        auto pipelines = detail::CreateFillPipelines(device.get(), target);

        if (!pipelines)
        {
            return std::unexpected{std::move(pipelines.error())};
        }

        auto surface = std::make_shared<detail::RenderSurface>(std::move(*context), target, std::move(*pipelines), std::move(multisample));
        surface->root.extent = size;

        // A sprite can sample this texture even before the first display().
        if (auto initialized = surface->renderer.renderToTexture(device.get(), texture->get(), size); !initialized)
        {
            return std::unexpected{std::move(initialized.error())};
        }

        auto output = std::make_shared<detail::TextureResource>(std::move(device), std::move(*texture), size, options);
        output->renderTarget = true;
        return RenderTexture{std::move(surface), Texture{std::move(output)}};
    }

    auto RenderTexture::size() const -> std::expected<Size, Error>
    {
        return texture_.size();
    }

    auto RenderTexture::texture() const noexcept -> const Texture&
    {
        return texture_;
    }

    auto RenderTexture::waitIdle() const -> std::expected<void, Error>
    {
        const auto output = texture_.resource_;

        if (!output)
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "Cannot wait on a moved-from render texture"}};
        }

        if (!SDL_WaitForGPUIdle(output->device.get()))
        {
            return detail::SDLError(ErrorCode::PresentationFailed, "SDL_WaitForGPUIdle");
        }

        return {};
    }

    auto RenderTexture::capture() const -> std::expected<Image, Error>
    {
        // Keep the displayed texture alive across the GPU wait, including a yield on WebGPU.
        const auto output = texture_.resource_;

        if (!output)
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "Cannot capture a moved-from render texture"}};
        }

        auto image = detail::DownloadTexture(output->device.get(), output->texture.get(), output->size, ErrorCode::TextureCaptureFailed);

        if (!image)
        {
            return image;
        }

        for (auto& pixel : image->pixels())
        {
            Unpremultiply(pixel);
        }

        return image;
    }

    auto RenderTexture::display() -> std::expected<void, Error>
    {
        const auto surface = surface_;

        if (!surface)
        {
            return {};
        }

        // Keep both resources alive if an allocation moves or replaces the target.
        const auto output = texture_.resource_;

        if (auto result = surface->submit(output.get()); !result)
        {
            return result;
        }

        return surface->renderer.renderToTexture(output->device.get(), output->texture.get(), output->size);
    }
}
