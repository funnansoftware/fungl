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
import :texture_rect;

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

    // Only single-sample outputs are sampled after drawing. A multisample attachment is discarded after resolve.
    [[nodiscard]] extern auto CreateColorTarget(SDL_GPUDevice* device, SDL_GPUTextureFormat format, Size size, ErrorCode code,
                                                SDL_GPUSampleCount samples = SDL_GPU_SAMPLECOUNT_1) -> std::expected<GPUTexture, Error>
    {
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = format;
        info.sample_count = samples;
        info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;

        if (samples == SDL_GPU_SAMPLECOUNT_1)
        {
            info.usage |= SDL_GPU_TEXTUREUSAGE_SAMPLER;
        }

        info.width = static_cast<Uint32>(size.width);
        info.height = static_cast<Uint32>(size.height);
        info.layer_count_or_depth = 1;
        info.num_levels = 1;
        GPUTexture texture{SDL_CreateGPUTexture(device, &info), {device}};

        if (!texture)
        {
            return SDLError(code, "SDL_CreateGPUTexture");
        }

        return texture;
    }

    // A native transfer row is aligned to 256 bytes, regardless of the sampled width.
    template <typename T>
        requires(std::same_as<T, Pixel> || std::same_as<T, std::uint8_t>)
    inline constexpr Uint32 TextureWidthAlignment = Uint32{256} / sizeof(T);

    template <typename T>
        requires(std::same_as<T, Pixel> || std::same_as<T, std::uint8_t>)
    [[nodiscard]] extern constexpr auto AlignedWidth(Uint32 width) noexcept -> Uint32
    {
        constexpr Uint32 alignment = TextureWidthAlignment<T>;
        return (width + alignment - 1) / alignment * alignment;
    }

    template <typename T>
        requires(std::same_as<T, Pixel> || std::same_as<T, std::uint8_t>)
    [[nodiscard]] extern constexpr auto TransferPitch(Uint32 width) noexcept -> Uint32
    {
#ifdef __EMSCRIPTEN__
        // SDL's WebGPU backend packs transfer rows tightly in both directions.
        return width;
#else
        return AlignedWidth<T>(width);
#endif
    }

    // The image stride, transfer pitch and destination width can all differ.
    template <typename T>
        requires(std::same_as<T, Pixel> || std::same_as<T, std::uint8_t>)
    // Texture.cpp also constructs uploads for updates.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    struct TextureUpload
    {
        Size size;
        TextureRect region;
        std::span<const T> pixels;

        [[nodiscard]] auto width() const noexcept -> Uint32
        {
            // Shaders can read the width of an image, so it stays exact. Text masks are uploaded whole and fill their transfer rows.
            const auto texels = static_cast<Uint32>(region.width);
            return std::same_as<T, std::uint8_t> ? AlignedWidth<T>(texels) : texels;
        }

        [[nodiscard]] auto pitch() const noexcept -> Uint32
        {
            return TransferPitch<T>(width());
        }

        [[nodiscard]] auto bytes() const noexcept -> Uint32
        {
            // Both dimension limits are multiples of the alignment and fit in a 32-bit transfer.
            static_assert(MaxTextureDimension <= std::numeric_limits<Uint32>::max() / sizeof(T) / MaxTextureDimension);
            return pitch() * static_cast<Uint32>(sizeof(T)) * static_cast<Uint32>(region.height);
        }

        auto writeRows(std::span<Uint8> buffer) const noexcept -> void
        {
            const auto stride = static_cast<std::size_t>(size.width);
            const auto start = (static_cast<std::size_t>(region.y) * stride) + static_cast<std::size_t>(region.x);
            const auto rowBytes = std::size_t{width()} * sizeof(T);
            const auto pitchBytes = std::size_t{pitch()} * sizeof(T);
            const auto height = static_cast<std::size_t>(region.height);

            for (std::size_t y = 0; y < height; ++y)
            {
                const auto source = pixels.subspan(start + (y * stride), static_cast<std::size_t>(region.width));
                const auto row = buffer.subspan(y * pitchBytes, rowBytes);
                std::memcpy(std::data(row), std::data(source), source.size_bytes());
                // Only a text mask has padding. Linear filtering blends its edge with no coverage.
                std::ranges::fill(row.subspan(source.size_bytes()), Uint8{});
            }
        }
    };

    [[nodiscard]] extern auto CopyPixels(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, SDL_GPUTransferBuffer* transfer,
                                         SDL_GPUTexture* texture, const TextureUpload<Pixel>& upload, bool reuseTransfer, ErrorCode code)
        -> std::expected<void, Error>
    {
        auto* mapped = static_cast<Uint8*>(SDL_MapGPUTransferBuffer(device, transfer, reuseTransfer));

        if (mapped == nullptr)
        {
            return SDLError(code, "SDL_MapGPUTransferBuffer");
        }

        upload.writeRows(std::span{mapped, upload.bytes()});
        SDL_UnmapGPUTransferBuffer(device, transfer);
        const CopyPass pass{SDL_BeginGPUCopyPass(commands)};

        if (!pass)
        {
            return SDLError(code, "SDL_BeginGPUCopyPass");
        }

        const auto [x, y, width, height] = upload.region;
        const SDL_GPUTextureTransferInfo source{
            .transfer_buffer = transfer, .offset = 0, .pixels_per_row = upload.pitch(), .rows_per_layer = static_cast<Uint32>(height)};
        const SDL_GPUTextureRegion destination{.texture = texture,
                                               .mip_level = 0,
                                               .layer = 0,
                                               .x = static_cast<Uint32>(x),
                                               .y = static_cast<Uint32>(y),
                                               .z = 0,
                                               .w = upload.width(),
                                               .h = static_cast<Uint32>(height),
                                               .d = 1};
#ifdef __EMSCRIPTEN__
        // SDL adds a byte to its temporary buffer for unaligned rows. At full height the padded rows
        // alone can reach WebGPU's 256 MiB limit. Copy the two halves from the same transfer buffer.
        if (height == MaxTextureDimension && destination.w % TextureWidthAlignment<Pixel> != 0)
        {
            auto rows = source;
            auto half = destination;
            half.h /= 2;
            rows.rows_per_layer = half.h;
            SDL_UploadToGPUTexture(pass.get(), &rows, &half, false);
            half.y += half.h;
            rows.offset = upload.bytes() / 2;
            SDL_UploadToGPUTexture(pass.get(), &rows, &half, false);
            return {};
        }
#endif

        // Cycling the destination discards its old contents. A partial update must keep every other texel.
        const bool replace = width == upload.size.width && height == upload.size.height;
        SDL_UploadToGPUTexture(pass.get(), &source, &destination, reuseTransfer && replace);
        return {};
    }

    [[nodiscard]] extern auto CreateTextureTransfer(SDL_GPUDevice* device, Uint32 bytes, ErrorCode code) -> std::expected<GPUTransfer, Error>
    {
        const SDL_GPUTransferBufferCreateInfo info{.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = bytes, .props = 0};
        GPUTransfer transfer{SDL_CreateGPUTransferBuffer(device, &info), {device}};

        if (!transfer)
        {
            return SDLError(code, "SDL_CreateGPUTransferBuffer");
        }

        return transfer;
    }

    [[nodiscard]] extern auto UploadTexture(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, Size size, std::span<const Pixel> pixels,
                                            ErrorCode code) -> std::expected<GPUTexture, Error>
    {
        if (auto valid = ValidateTextureSize(size, code); !valid)
        {
            return std::unexpected{std::move(valid.error())};
        }

        if (std::size(pixels) != static_cast<std::size_t>(size.width) * static_cast<std::size_t>(size.height))
        {
            return std::unexpected{Error{.code = code, .message = "Pixel data does not match the texture dimensions"}};
        }

        const TextureUpload<Pixel> upload{.size = size, .region = {.width = size.width, .height = size.height}, .pixels = pixels};
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width = upload.width();
        info.height = static_cast<Uint32>(size.height);
        info.layer_count_or_depth = 1;
        info.num_levels = 1;
        GPUTexture texture{SDL_CreateGPUTexture(device, &info), {device}};

        if (!texture)
        {
            return SDLError(code, "SDL_CreateGPUTexture");
        }

        const auto transfer = CreateTextureTransfer(device, upload.bytes(), code);

        if (!transfer)
        {
            return std::unexpected{transfer.error()};
        }

        if (auto copied = CopyPixels(device, commands, transfer->get(), texture.get(), upload, false, code); !copied)
        {
            return std::unexpected{std::move(copied.error())};
        }

        return texture;
    }
}
