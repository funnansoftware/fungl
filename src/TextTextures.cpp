module;

#include <SDL3/SDL.h>

module fungl:text_textures;

import std;
import :error;
import :gpu_deleter;
import :sdl_error;
import :text_mask;
import :text_run;

namespace fungl::detail
{
    class TextTextures
    {
    public:
        [[nodiscard]] auto prepare(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, std::span<const TextRun> runs) -> std::expected<void, Error>
        {
            if (!sampler_)
            {
                SDL_GPUSamplerCreateInfo info{};
                info.min_filter = SDL_GPU_FILTER_LINEAR;
                info.mag_filter = SDL_GPU_FILTER_LINEAR;
                info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
                info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
                sampler_ = Sampler{SDL_CreateGPUSampler(device, &info), {device}};

                if (!sampler_)
                {
                    return sdlError(ErrorCode::PresentationFailed, "SDL_CreateGPUSampler");
                }
            }

            for (const auto& run : runs)
            {
                if (textures_.contains(run.mask))
                {
                    continue;
                }

                auto texture = upload(device, commands, *run.mask);

                if (!texture)
                {
                    return std::unexpected{std::move(texture.error())};
                }

                textures_.emplace(run.mask, std::move(*texture));
            }

            return {};
        }

        auto discardUnused() -> void
        {
            std::erase_if(textures_, [](const auto& item) { return item.first.expired(); });
        }

        auto bind(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* pass, const TextRun& run, float x, float y) const -> void
        {
            const auto texture = textures_.find(run.mask);
            const SDL_GPUTextureSamplerBinding binding{texture->second.get(), sampler_.get()};
            SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
            const auto [width, height] = run.mask->size;
            const std::array bounds{x, y, 1.0f / static_cast<float>(textureWidth(width)), 1.0f / static_cast<float>(height)};
            SDL_PushGPUFragmentUniformData(commands, 0, std::data(bounds), sizeof(bounds));
        }

    private:
        using Texture = std::unique_ptr<SDL_GPUTexture, GPUDeleter<SDL_GPUTexture, SDL_ReleaseGPUTexture>>;
        using Sampler = std::unique_ptr<SDL_GPUSampler, GPUDeleter<SDL_GPUSampler, SDL_ReleaseGPUSampler>>;
        using Transfer = std::unique_ptr<SDL_GPUTransferBuffer, GPUDeleter<SDL_GPUTransferBuffer, SDL_ReleaseGPUTransferBuffer>>;
        using CopyPass = std::unique_ptr<SDL_GPUCopyPass, decltype(&SDL_EndGPUCopyPass)>;

        // SDL's WebGPU backend derives row stride from the destination width.
        // Match it to the aligned transfer pitch and exclude padding from the quad.
        [[nodiscard]] static constexpr auto textureWidth(int width) noexcept -> Uint32
        {
            constexpr Uint32 alignment = 256;
            return (static_cast<Uint32>(width) + alignment - 1) / alignment * alignment;
        }

        [[nodiscard]] static auto upload(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, const TextMask& mask) -> std::expected<Texture, Error>
        {
            const auto width = static_cast<Uint32>(mask.size.width);
            const auto height = static_cast<Uint32>(mask.size.height);
            const Uint32 pitch = textureWidth(mask.size.width);

            if (height > std::numeric_limits<Uint32>::max() / pitch)
            {
                return std::unexpected{Error{ErrorCode::PresentationFailed, "Text exceeds the GPU transfer buffer size limit"}};
            }

            SDL_GPUTextureCreateInfo info{};
            info.type = SDL_GPU_TEXTURETYPE_2D;
            info.format = SDL_GPU_TEXTUREFORMAT_R8_UNORM;
            info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
            info.width = pitch;
            info.height = height;
            info.layer_count_or_depth = 1;
            info.num_levels = 1;
            Texture texture{SDL_CreateGPUTexture(device, &info), {device}};

            if (!texture)
            {
                return sdlError(ErrorCode::PresentationFailed, "SDL_CreateGPUTexture");
            }

            const SDL_GPUTransferBufferCreateInfo transferInfo{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, pitch * height, 0};
            const Transfer transfer{SDL_CreateGPUTransferBuffer(device, &transferInfo), {device}};

            if (!transfer)
            {
                return sdlError(ErrorCode::PresentationFailed, "SDL_CreateGPUTransferBuffer");
            }

            auto* mapped = static_cast<Uint8*>(SDL_MapGPUTransferBuffer(device, transfer.get(), false));

            if (!mapped)
            {
                return sdlError(ErrorCode::PresentationFailed, "SDL_MapGPUTransferBuffer");
            }

            for (Uint32 y = 0; y < height; ++y)
            {
                auto* row = mapped + y * pitch;
                std::memcpy(row, std::data(mask.pixels) + y * width, width);
                std::memset(row + width, 0, pitch - width);
            }

            SDL_UnmapGPUTransferBuffer(device, transfer.get());
            const CopyPass pass{SDL_BeginGPUCopyPass(commands), SDL_EndGPUCopyPass};

            if (!pass)
            {
                return sdlError(ErrorCode::PresentationFailed, "SDL_BeginGPUCopyPass");
            }

            const SDL_GPUTextureTransferInfo source{transfer.get(), 0, pitch, height};
            const SDL_GPUTextureRegion destination{texture.get(), 0, 0, 0, 0, 0, pitch, height, 1};
            SDL_UploadToGPUTexture(pass.get(), &source, &destination, false);
            return texture;
        }

        Sampler sampler_;
        // A label or a retained frame keeps its mask alive. The cache itself does not.
        std::map<std::weak_ptr<const TextMask>, Texture, std::owner_less<>> textures_;
    };
}
