module;

#include <SDL3/SDL.h>

module fungl:texture_bindings;

import std;
import :error;
import :gpu_deleter;
import :pixel;
import :sdl_error;
import :texture_resource;
import :texture_run;
import :texture_upload;

namespace fungl::detail
{
    class TextureBindings
    {
    public:
        [[nodiscard]] auto prepare(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, std::span<const TextureRun> runs)
            -> std::expected<void, Error>
        {
            for (const auto& run : runs)
            {
                const auto* mask = std::get_if<Mask>(&run.source);
                auto& sampler = mask ? linear_ : nearest_;

                if (!sampler)
                {
                    SDL_GPUSamplerCreateInfo info{};
                    info.min_filter = info.mag_filter = mask ? SDL_GPU_FILTER_LINEAR : SDL_GPU_FILTER_NEAREST;
                    info.address_mode_u = info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
                    sampler = Sampler{SDL_CreateGPUSampler(device, &info), {device}};

                    if (!sampler)
                    {
                        return sdlError(ErrorCode::PresentationFailed, "SDL_CreateGPUSampler");
                    }
                }

                // Sprites already own their GPU texture. Only text needs a per-window upload.
                if (!mask || masks_.contains(*mask))
                {
                    continue;
                }

                auto texture = uploadTexture(device, commands, (*mask)->size, std::span{(*mask)->pixels}, ErrorCode::PresentationFailed);

                if (!texture)
                {
                    return std::unexpected{std::move(texture.error())};
                }

                masks_.emplace(*mask, std::move(*texture));
            }

            return {};
        }

        auto discardUnused() -> void
        {
            std::erase_if(masks_, [](const auto& item) { return item.first.expired(); });
        }

        auto bind(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* pass, const TextureRun& run) const -> void
        {
            SDL_GPUTextureSamplerBinding binding{};
            const auto* mask = std::get_if<Mask>(&run.source);
            Size size{};

            if (mask)
            {
                binding = {masks_.find(*mask)->second.get(), linear_.get()};
                size = (*mask)->size;
            }
            else
            {
                const auto& resource = *std::get<std::shared_ptr<const TextureResource>>(run.source);
                binding = {resource.texture.get(), nearest_.get()};
                size = resource.size;
            }

            SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
            const auto width = mask ? textureWidth<std::uint8_t>(size.width) : textureWidth<Pixel>(size.width);
            const std::array info{1.0f / static_cast<float>(width), 1.0f / static_cast<float>(size.height), mask ? 1.0f : 0.0f, 0.0f};
            SDL_PushGPUFragmentUniformData(commands, 0, std::data(info), sizeof(info));
        }

    private:
        using Mask = std::shared_ptr<const TextMask>;
        using Sampler = std::unique_ptr<SDL_GPUSampler, GPUDeleter<SDL_GPUSampler, SDL_ReleaseGPUSampler>>;

        Sampler linear_;
        Sampler nearest_;
        // A label or a retained frame keeps its mask alive. The cache itself does not.
        std::map<std::weak_ptr<const TextMask>, GPUTexture, std::owner_less<>> masks_;
    };
}
