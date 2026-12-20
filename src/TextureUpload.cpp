module;

#include <SDL3/SDL.h>

module fungl:texture_upload;

import std;
import :error;
import :gpu_deleter;
import :pixel;
import :sdl_error;
import :size;

namespace fungl::detail
{
    using GPUTexture = std::unique_ptr<SDL_GPUTexture, GPUDeleter<SDL_GPUTexture, SDL_ReleaseGPUTexture>>;

    // SDL's WebGPU backend derives the row stride from the destination width.
    // Pad the texture to the transfer pitch and keep the padding outside the UVs.
    template <typename T>
        requires(std::same_as<T, Pixel> || std::same_as<T, std::uint8_t>)
    [[nodiscard]] constexpr auto textureWidth(int width) noexcept -> Uint32
    {
        constexpr Uint32 rowAlignment = 256;
        constexpr Uint32 alignment = rowAlignment / sizeof(T);
        return (static_cast<Uint32>(width) + alignment - 1) / alignment * alignment;
    }

    template <typename T>
        requires(std::same_as<T, Pixel> || std::same_as<T, std::uint8_t>)
    [[nodiscard]] auto uploadTexture(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, Size size, std::span<const T> pixels, ErrorCode code)
        -> std::expected<GPUTexture, Error>
    {
        using Transfer = std::unique_ptr<SDL_GPUTransferBuffer, GPUDeleter<SDL_GPUTransferBuffer, SDL_ReleaseGPUTransferBuffer>>;
        using CopyPass = std::unique_ptr<SDL_GPUCopyPass, decltype(&SDL_EndGPUCopyPass)>;

#ifdef __EMSCRIPTEN__
        // SDL requests WebGPU's default limits. Invalid WebGPU objects can still have non-null handles.
        constexpr int maxDimension = 8192;
#else
        // SDL_GPU's 2D dimension check otherwise only runs in device debug mode.
        constexpr int maxDimension = 16384;
#endif

        if (size.width <= 0 || size.height <= 0 || size.width > maxDimension || size.height > maxDimension)
        {
            return std::unexpected{Error{code, std::format("Texture dimensions must be between 1 and {}", maxDimension)}};
        }

        constexpr Uint32 bytesPerPixel = sizeof(T);
        const Uint32 width = textureWidth<T>(size.width);
        const auto height = static_cast<Uint32>(size.height);

        // Both dimension limits are multiples of the alignment and fit in a 32-bit transfer.
        static_assert(maxDimension <= std::numeric_limits<Uint32>::max() / bytesPerPixel / maxDimension);
        const Uint32 pitch = width * bytesPerPixel;
        const Uint32 rowBytes = static_cast<Uint32>(size.width) * bytesPerPixel;

        if (pixels.size_bytes() != rowBytes * height)
        {
            return std::unexpected{Error{code, "Pixel data does not match the texture dimensions and format"}};
        }

        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = std::same_as<T, Pixel> ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM : SDL_GPU_TEXTUREFORMAT_R8_UNORM;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width = width;
        info.height = height;
        info.layer_count_or_depth = 1;
        info.num_levels = 1;
        GPUTexture texture{SDL_CreateGPUTexture(device, &info), {device}};

        if (!texture)
        {
            return sdlError(code, "SDL_CreateGPUTexture");
        }

        const SDL_GPUTransferBufferCreateInfo transferInfo{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, pitch * height, 0};
        const Transfer transfer{SDL_CreateGPUTransferBuffer(device, &transferInfo), {device}};

        if (!transfer)
        {
            return sdlError(code, "SDL_CreateGPUTransferBuffer");
        }

        auto* mapped = static_cast<Uint8*>(SDL_MapGPUTransferBuffer(device, transfer.get(), false));

        if (!mapped)
        {
            return sdlError(code, "SDL_MapGPUTransferBuffer");
        }

        const auto bytes = std::as_bytes(pixels);

        for (Uint32 y = 0; y < height; ++y)
        {
            auto* row = mapped + y * pitch;
            std::memcpy(row, std::data(bytes) + y * rowBytes, rowBytes);
            std::memset(row + rowBytes, 0, pitch - rowBytes);
        }

        SDL_UnmapGPUTransferBuffer(device, transfer.get());
        const CopyPass pass{SDL_BeginGPUCopyPass(commands), SDL_EndGPUCopyPass};

        if (!pass)
        {
            return sdlError(code, "SDL_BeginGPUCopyPass");
        }

        const SDL_GPUTextureTransferInfo source{transfer.get(), 0, width, height};
        const SDL_GPUTextureRegion destination{texture.get(), 0, 0, 0, 0, 0, width, height, 1};
        SDL_UploadToGPUTexture(pass.get(), &source, &destination, false);
        return texture;
    }
}
