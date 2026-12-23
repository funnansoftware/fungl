module;

#include <SDL3/SDL.h>

module fungl;

import std;
import :context;
import :gpu_deleter;
import :image;
import :renderer;
import :sdl_error;
import :surface;
import :texture_upload;
import :window;

#include "WindowTestAccess.h"

namespace fungl::detail
{
    struct WindowTestAccess
    {
        [[nodiscard]] static auto observePending(Window& window) noexcept -> std::weak_ptr<const DrawList>
        {
            return window.pendingDrawList();
        }

        // Replay the displayed frame with the same pipelines, buffers and views.
        // A separate color target keeps readback independent of desktop scaling and occlusion.
        [[nodiscard]] static auto captureFrame(const Window& window) -> std::expected<Image, Error>
        {
            constexpr Size size{.width = 256, .height = 128};
            constexpr Uint32 bytes = sizeof(Pixel) * size.width * size.height;
            constexpr auto rowAlignment = 256;
            static_assert(sizeof(Pixel) == 4 && (size.width * sizeof(Pixel)) % rowAlignment == 0);
            constexpr auto code = ErrorCode::PresentationFailed;
            const auto surface = window.surface_;

            if (!surface)
            {
                return std::unexpected{Error{.code = code, .message = "Cannot capture a closed window"}};
            }

            auto* device = surface->context->device.get();
            auto* native = surface->window.get();
            SDL_GPUTextureCreateInfo info{};
            info.type = SDL_GPU_TEXTURETYPE_2D;
            info.format = SDL_GetGPUSwapchainTextureFormat(device, native);

            if (info.format != SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM && info.format != SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM)
            {
                return std::unexpected{Error{.code = code, .message = "Frame capture requires a BGRA8 or RGBA8 swapchain"}};
            }

            info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
            info.width = size.width;
            info.height = size.height;
            info.layer_count_or_depth = 1;
            info.num_levels = 1;
            const GPUTexture texture{SDL_CreateGPUTexture(device, &info), {device}};

            if (!texture)
            {
                return SDLError(code, "SDL_CreateGPUTexture");
            }

            SDL_GPUTransferBufferCreateInfo transferInfo{};
            transferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
            transferInfo.size = bytes;
            const GPUTransfer transfer{SDL_CreateGPUTransferBuffer(device, &transferInfo), {device}};

            if (!transfer)
            {
                return SDLError(code, "SDL_CreateGPUTransferBuffer");
            }

            CommandBuffer commands{SDL_AcquireGPUCommandBuffer(device), SDL_CancelGPUCommandBuffer};

            if (!commands)
            {
                return SDLError(code, "SDL_AcquireGPUCommandBuffer");
            }

            SDL_GPUColorTargetInfo target{};
            target.texture = texture.get();

            if (auto result = surface->renderer.recordFrame(device, native, commands.get(), target, size); !result)
            {
                return std::unexpected{std::move(result.error())};
            }

            auto* pass = SDL_BeginGPUCopyPass(commands.get());

            if (pass == nullptr)
            {
                return SDLError(code, "SDL_BeginGPUCopyPass");
            }

            const SDL_GPUTextureRegion source{
                .texture = texture.get(), .mip_level = 0, .layer = 0, .x = 0, .y = 0, .z = 0, .w = size.width, .h = size.height, .d = 1};
            const SDL_GPUTextureTransferInfo destination{
                .transfer_buffer = transfer.get(), .offset = 0, .pixels_per_row = size.width, .rows_per_layer = size.height};
            SDL_DownloadFromGPUTexture(pass, &source, &destination);
            SDL_EndGPUCopyPass(pass);

            if (!SDL_SubmitGPUCommandBuffer(commands.release()) || !SDL_WaitForGPUIdle(device))
            {
                return SDLError(code, "Frame readback");
            }

            auto image = Image::create(size);

            if (!image)
            {
                return image;
            }

            const auto* mapped = SDL_MapGPUTransferBuffer(device, transfer.get(), false);

            if (mapped == nullptr)
            {
                return SDLError(code, "SDL_MapGPUTransferBuffer");
            }

            std::memcpy(std::data(image->pixels()), mapped, bytes);
            SDL_UnmapGPUTransferBuffer(device, transfer.get());

            if (info.format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM)
            {
                for (auto& pixel : image->pixels())
                {
                    std::swap(pixel.r, pixel.b);
                }
            }

            return image;
        }
    };
}

namespace test
{
    extern "C++" auto ObservePending(fungl::Window& window) noexcept -> std::weak_ptr<const fungl::DrawList>
    {
        return fungl::detail::WindowTestAccess::observePending(window);
    }

    extern "C++" auto CaptureFrame(const fungl::Window& window) -> std::expected<fungl::Image, fungl::Error>
    {
        return fungl::detail::WindowTestAccess::captureFrame(window);
    }
}
