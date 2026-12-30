module;

#include <SDL3/SDL.h>

module fungl:texture_download;

import std;
import :error;
import :gpu_deleter;
import :image;
import :pixel;
import :renderer;
import :sdl_deleter;
import :sdl_error;
import :size;
import :texture_upload;

namespace fungl::detail
{
    // Append a readback to the caller's commands. The caller interprets the four channels.
    [[nodiscard]] extern auto DownloadTexture(SDL_GPUDevice* device, CommandBuffer commands, SDL_GPUTexture* texture, Size size, ErrorCode code)
        -> std::expected<Image, Error>
    {
        const auto width = static_cast<Uint32>(size.width);
        const auto height = static_cast<Uint32>(size.height);
        const auto pitch = TransferPitch<Pixel>(width);
        static_assert(sizeof(Pixel) == 4);
        static_assert(MaxTextureDimension <= std::numeric_limits<Uint32>::max() / sizeof(Pixel) / MaxTextureDimension);
        const auto bytes = pitch * static_cast<Uint32>(sizeof(Pixel)) * height;
        const SDL_GPUTransferBufferCreateInfo info{.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, .size = bytes, .props = 0};
        const GPUTransfer transfer{SDL_CreateGPUTransferBuffer(device, &info), {device}};

        if (!transfer)
        {
            return SDLError(code, "SDL_CreateGPUTransferBuffer");
        }

        {
            const CopyPass pass{SDL_BeginGPUCopyPass(commands.get())};

            if (!pass)
            {
                return SDLError(code, "SDL_BeginGPUCopyPass");
            }

            const SDL_GPUTextureRegion source{
                .texture = texture, .mip_level = 0, .layer = 0, .x = 0, .y = 0, .z = 0, .w = width, .h = height, .d = 1};
            const SDL_GPUTextureTransferInfo destination{
                .transfer_buffer = transfer.get(), .offset = 0, .pixels_per_row = pitch, .rows_per_layer = height};
            SDL_DownloadFromGPUTexture(pass.get(), &source, &destination);
        }

        // Wait only for this submission. Other targets share the same device.
        using Fence = std::unique_ptr<SDL_GPUFence, GPUDeleter<SDL_GPUFence, SDL_ReleaseGPUFence>>;
        const Fence fence{SDL_SubmitGPUCommandBufferAndAcquireFence(commands.release()), {device}};

        if (!fence)
        {
            return SDLError(code, "SDL_SubmitGPUCommandBufferAndAcquireFence");
        }

        auto* const pending = fence.get();

        if (!SDL_WaitForGPUFences(device, true, &pending, 1))
        {
            return SDLError(code, "SDL_WaitForGPUFences");
        }

        auto image = Image::create(size);

        if (!image)
        {
            return image;
        }

        const auto* mapped = static_cast<const std::byte*>(SDL_MapGPUTransferBuffer(device, transfer.get(), false));

        if (mapped == nullptr)
        {
            return SDLError(code, "SDL_MapGPUTransferBuffer");
        }

        const std::span buffer{mapped, bytes};
        const auto pixels = image->pixels();

        for (std::size_t y = 0; y < height; ++y)
        {
            const auto row = pixels.subspan(y * width, width);
            const auto source = buffer.subspan(y * pitch * sizeof(Pixel), row.size_bytes());
            std::memcpy(std::data(row), std::data(source), row.size_bytes());
        }

        SDL_UnmapGPUTransferBuffer(device, transfer.get());
        return image;
    }

    [[nodiscard]] extern auto DownloadTexture(SDL_GPUDevice* device, SDL_GPUTexture* texture, Size size, ErrorCode code)
        -> std::expected<Image, Error>
    {
        CommandBuffer commands{SDL_AcquireGPUCommandBuffer(device), SDL_CancelGPUCommandBuffer};

        if (!commands)
        {
            return SDLError(code, "SDL_AcquireGPUCommandBuffer");
        }

        return DownloadTexture(device, std::move(commands), texture, size, code);
    }
}
