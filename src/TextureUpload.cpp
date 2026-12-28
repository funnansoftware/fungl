module;

#include <SDL3/SDL.h>

module fungl:texture_upload;

import std;
import :error;
import :gpu_deleter;
import :pixel;
import :sdl_deleter;
import :sdl_error;
import :size;

namespace fungl::detail
{
    using GPUTexture = std::unique_ptr<SDL_GPUTexture, GPUDeleter<SDL_GPUTexture, SDL_ReleaseGPUTexture>>;

#ifdef __EMSCRIPTEN__
    // SDL requests WebGPU's default limits. Invalid WebGPU objects can still have non-null handles.
    inline constexpr int MaxTextureDimension = 8192;
#else
    // SDL_GPU's 2D dimension check otherwise only runs in device debug mode.
    inline constexpr int MaxTextureDimension = 16384;
#endif

    [[nodiscard]] extern auto ValidateTextureSize(Size size, ErrorCode code) -> std::expected<void, Error>
    {
        if (size.width <= 0 || size.height <= 0 || size.width > MaxTextureDimension || size.height > MaxTextureDimension)
        {
            return std::unexpected{Error{.code = code, .message = std::format("Texture dimensions must be between 1 and {}", MaxTextureDimension)}};
        }

        return {};
    }

    // SDL's WebGPU backend derives the row stride from the destination width.
    // Pad the texture to the transfer pitch and keep the padding outside the UVs.
    template <typename T>
        requires(std::same_as<T, Pixel> || std::same_as<T, std::uint8_t>)
    inline constexpr Uint32 TextureWidthAlignment = Uint32{256} / sizeof(T);

    template <typename T>
        requires(std::same_as<T, Pixel> || std::same_as<T, std::uint8_t>)
    [[nodiscard]] extern constexpr auto TextureWidth(int width) noexcept -> Uint32
    {
        constexpr Uint32 alignment = TextureWidthAlignment<T>;
        return (static_cast<Uint32>(width) + alignment - 1) / alignment * alignment;
    }

    // Fill a mapped transfer buffer with the padded rows of a texture.
    template <typename T>
        requires(std::same_as<T, Pixel> || std::same_as<T, std::uint8_t>)
    extern auto WriteRows(std::span<Uint8> buffer, Size size, std::span<const T> pixels) noexcept -> void
    {
        const std::size_t pitch = std::size_t{TextureWidth<T>(size.width)} * sizeof(T);
        const std::size_t rowBytes = static_cast<std::size_t>(size.width) * sizeof(T);
        const auto height = static_cast<std::size_t>(size.height);
        const auto bytes = std::as_bytes(pixels);

        for (std::size_t y = 0; y < height; ++y)
        {
            const auto sourceRow = bytes.subspan(y * rowBytes, rowBytes);
            const auto row = buffer.subspan(y * pitch, pitch);
            std::memcpy(std::data(row), std::data(sourceRow), rowBytes);

            if constexpr (std::same_as<T, Pixel>)
            {
                // Repeat the last pixel so linear filtering does not blend the edge into empty padding.
                const auto last = sourceRow.last(sizeof(T));

                for (std::size_t x = rowBytes; x < pitch; x += sizeof(T))
                {
                    std::memcpy(std::data(row.subspan(x, sizeof(T))), std::data(last), sizeof(T));
                }
            }
            else
            {
                std::ranges::fill(row.subspan(rowBytes), Uint8{});
            }
        }
    }

    // Write the pixels to a transfer buffer and record their copy to the texture.
    // Cycle both when earlier commands may still use them.
    template <typename T>
        requires(std::same_as<T, Pixel> || std::same_as<T, std::uint8_t>)
    [[nodiscard]] extern auto CopyPixels(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, SDL_GPUTransferBuffer* transfer,
                                         SDL_GPUTexture* texture, Size size, std::span<const T> pixels, bool cycle, ErrorCode code)
        -> std::expected<void, Error>
    {
        const Uint32 width = TextureWidth<T>(size.width);
        const auto height = static_cast<Uint32>(size.height);
        auto* mapped = static_cast<Uint8*>(SDL_MapGPUTransferBuffer(device, transfer, cycle));

        if (mapped == nullptr)
        {
            return SDLError(code, "SDL_MapGPUTransferBuffer");
        }

        WriteRows(std::span{mapped, std::size_t{width} * sizeof(T) * height}, size, pixels);
        SDL_UnmapGPUTransferBuffer(device, transfer);
        const CopyPass pass{SDL_BeginGPUCopyPass(commands)};

        if (!pass)
        {
            return SDLError(code, "SDL_BeginGPUCopyPass");
        }

        const SDL_GPUTextureTransferInfo source{.transfer_buffer = transfer, .offset = 0, .pixels_per_row = width, .rows_per_layer = height};
        const SDL_GPUTextureRegion destination{
            .texture = texture, .mip_level = 0, .layer = 0, .x = 0, .y = 0, .z = 0, .w = width, .h = height, .d = 1};
        SDL_UploadToGPUTexture(pass.get(), &source, &destination, cycle);
        return {};
    }

    // Create a transfer buffer that holds one padded upload.
    template <typename T>
        requires(std::same_as<T, Pixel> || std::same_as<T, std::uint8_t>)
    [[nodiscard]] extern auto CreateTextureTransfer(SDL_GPUDevice* device, Size size, ErrorCode code) -> std::expected<GPUTransfer, Error>
    {
        // Both dimension limits are multiples of the alignment and fit in a 32-bit transfer.
        static_assert(MaxTextureDimension <= std::numeric_limits<Uint32>::max() / sizeof(T) / MaxTextureDimension);
        const Uint32 bytes = TextureWidth<T>(size.width) * static_cast<Uint32>(sizeof(T)) * static_cast<Uint32>(size.height);
        const SDL_GPUTransferBufferCreateInfo info{.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = bytes, .props = 0};
        GPUTransfer transfer{SDL_CreateGPUTransferBuffer(device, &info), {device}};

        if (!transfer)
        {
            return SDLError(code, "SDL_CreateGPUTransferBuffer");
        }

        return transfer;
    }

    template <typename T>
        requires(std::same_as<T, Pixel> || std::same_as<T, std::uint8_t>)
    [[nodiscard]] extern auto UploadTexture(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, Size size, std::span<const T> pixels,
                                            ErrorCode code) -> std::expected<GPUTexture, Error>
    {
        if (auto valid = ValidateTextureSize(size, code); !valid)
        {
            return std::unexpected{std::move(valid.error())};
        }

        if (std::size(pixels) != static_cast<std::size_t>(size.width) * static_cast<std::size_t>(size.height))
        {
            return std::unexpected{Error{.code = code, .message = "Pixel data does not match the texture dimensions and format"}};
        }

        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = std::same_as<T, Pixel> ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM : SDL_GPU_TEXTUREFORMAT_R8_UNORM;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width = TextureWidth<T>(size.width);
        info.height = static_cast<Uint32>(size.height);
        info.layer_count_or_depth = 1;
        info.num_levels = 1;
        GPUTexture texture{SDL_CreateGPUTexture(device, &info), {device}};

        if (!texture)
        {
            return SDLError(code, "SDL_CreateGPUTexture");
        }

        const auto transfer = CreateTextureTransfer<T>(device, size, code);

        if (!transfer)
        {
            return std::unexpected{transfer.error()};
        }

        if (auto copied = CopyPixels(device, commands, transfer->get(), texture.get(), size, pixels, false, code); !copied)
        {
            return std::unexpected{std::move(copied.error())};
        }

        return texture;
    }
}
