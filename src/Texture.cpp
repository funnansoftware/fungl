module;

#include <SDL3/SDL.h>

module fungl;

import std;
import :context;
import :sdl_error;
import :texture_resource;
import :texture_upload;

namespace fungl
{
    auto Texture::create(const Image& image) -> std::expected<Texture, Error>
    {
        if (std::empty(image.pixels()))
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidImage, .message = "Cannot upload an empty image"}};
        }

        auto context = Window::Context::acquire();

        if (!context)
        {
            return std::unexpected{std::move(context.error())};
        }

        constexpr auto code = ErrorCode::TextureCreationFailed;
        std::shared_ptr<SDL_GPUDevice> device{*context, (*context)->device.get()};
        std::unique_ptr<SDL_GPUCommandBuffer, decltype(&SDL_CancelGPUCommandBuffer)> commands{SDL_AcquireGPUCommandBuffer(device.get()),
                                                                                              SDL_CancelGPUCommandBuffer};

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

        return Texture{std::make_shared<detail::TextureResource>(std::move(device), std::move(*texture), image.size())};
    }

    auto Texture::size() const noexcept -> Size
    {
        return resource_ ? resource_->size : Size{};
    }
}
