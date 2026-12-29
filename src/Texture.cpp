module;

#include <SDL3/SDL.h>

module fungl;

import std;
import :context;
import :pixel;
import :sdl_deleter;
import :sdl_error;
import :texture_rect;
import :texture_resource;
import :texture_upload;

namespace fungl
{
    auto Texture::create(const Image& image, TextureOptions options) -> std::expected<Texture, Error>
    {
        if (std::empty(image.pixels()))
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidImage, .message = "Cannot upload an empty image"}};
        }

        if (auto valid = detail::ValidateTextureOptions(options); !valid)
        {
            return std::unexpected{std::move(valid.error())};
        }

        // A repeating sampler would tile the row padding along with the image.
        const auto width = image.size().width;

        if (options.wrap == TextureWrap::Repeat && detail::TextureWidth<Pixel>(width) != static_cast<Uint32>(width))
        {
            return std::unexpected{
                Error{.code = ErrorCode::TextureCreationFailed,
                      .message = std::format("A repeating texture's width must be a multiple of {}", detail::TextureWidthAlignment<Pixel>)}};
        }

        auto context = detail::Context::acquire();

        if (!context)
        {
            return std::unexpected{std::move(context.error())};
        }

        constexpr auto code = ErrorCode::TextureCreationFailed;
        std::shared_ptr<SDL_GPUDevice> device{*context, (*context)->device.get()};
        std::unique_ptr<SDL_GPUCommandBuffer, detail::SDLDeleter<SDL_CancelGPUCommandBuffer>> commands{SDL_AcquireGPUCommandBuffer(device.get())};

        if (!commands)
        {
            return detail::SDLError(code, "SDL_AcquireGPUCommandBuffer");
        }

        auto texture = detail::UploadTexture(device.get(), commands.get(), image.size(), image.pixels(), code);

        if (!texture)
        {
            return std::unexpected{std::move(texture.error())};
        }

        if (!SDL_SubmitGPUCommandBuffer(commands.release()))
        {
            return detail::SDLError(code, "SDL_SubmitGPUCommandBuffer");
        }

        return Texture{std::make_shared<detail::TextureResource>(std::move(device), std::move(*texture), image.size(), options)};
    }

    auto Texture::size() const noexcept -> Size
    {
        return resource_ ? resource_->size : Size{};
    }

    auto Texture::options() const noexcept -> TextureOptions
    {
        return resource_ ? resource_->options : TextureOptions{};
    }

    auto Texture::update(const Image& image) -> std::expected<void, Error>
    {
        const auto [width, height] = image.size();
        return update(image, {.width = width, .height = height});
    }

    auto Texture::update(const Image& image, TextureRect region) -> std::expected<void, Error>
    {
        if (!resource_)
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "Cannot update a moved-from texture"}};
        }

        if (resource_->renderTarget)
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "Only the render target can write to this texture"}};
        }

        if (image.size() != resource_->size)
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidImage, .message = "The image size must match the texture size"}};
        }

        const auto [width, height] = resource_->size;

        if (region.x < 0 || region.y < 0 || region.width <= 0 || region.height <= 0 || region.x > width - region.width
            || region.y > height - region.height)
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidImage, .message = "The update region must be nonempty and inside the texture"}};
        }

        constexpr auto code = ErrorCode::TextureUpdateFailed;
        auto* device = resource_->device.get();
        const detail::TextureUpload<Pixel> upload{.size = image.size(), .region = region, .pixels = image.pixels()};
        const auto bytes = upload.bytes();

        if (bytes > resource_->transferBytes)
        {
            auto transfer = detail::CreateTextureTransfer(device, bytes, code);

            if (!transfer)
            {
                return std::unexpected{std::move(transfer.error())};
            }

            resource_->transfer = std::move(*transfer);
            resource_->transferBytes = bytes;
        }

        std::unique_ptr<SDL_GPUCommandBuffer, detail::SDLDeleter<SDL_CancelGPUCommandBuffer>> commands{SDL_AcquireGPUCommandBuffer(device)};

        if (!commands)
        {
            return detail::SDLError(code, "SDL_AcquireGPUCommandBuffer");
        }

        if (auto copied = detail::CopyPixels(device, commands.get(), resource_->transfer.get(), resource_->texture.get(), upload, true, code);
            !copied)
        {
            return std::unexpected{std::move(copied.error())};
        }

        if (!SDL_SubmitGPUCommandBuffer(commands.release()))
        {
            return detail::SDLError(code, "SDL_SubmitGPUCommandBuffer");
        }

        return {};
    }
}
