module;

#include <SDL3/SDL.h>

module fungl:texture_bindings;

import std;
import :error;
import :gpu_deleter;
import :sdl_error;
import :text_mask;
import :texture_resource;
import :texture_run;
import :texture_upload;

namespace fungl::detail
{
    // TriangleRenderer stores these bindings by value in the renderer partition.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    class TextureBindings
    {
    public:
        [[nodiscard]] auto prepare(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, std::span<const TextureRun> runs)
            -> std::expected<void, Error>
        {
            // A retained entry can change textures, so never leave a combination for later.
            if (!std::empty(runs))
            {
                if (auto created = createSamplers(device); !created)
                {
                    return created;
                }
            }

            for (const auto& run : runs)
            {
                const auto* mask = std::get_if<Mask>(&run.source);

                // Sprites already own their GPU texture. Only text needs a per-window upload.
                if (mask == nullptr || masks_.contains(*mask))
                {
                    continue;
                }

                auto texture = UploadTexture(device, commands, (*mask)->size, std::span{(*mask)->pixels}, ErrorCode::PresentationFailed);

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

        auto bind(SDL_GPURenderPass* pass, const TextureRun& run) const -> void
        {
            SDL_GPUTextureSamplerBinding binding{};

            if (const auto* mask = std::get_if<Mask>(&run.source))
            {
                const auto filter = (*mask)->nearest ? TextureFilter::Nearest : TextureFilter::Linear;
                binding = {.texture = masks_.find(*mask)->second.get(), .sampler = sampler({.filter = filter})};
            }
            else if (const auto* texture = std::get_if<std::shared_ptr<const TextureResource>>(&run.source))
            {
                binding = {.texture = (*texture)->texture.get(), .sampler = sampler((*texture)->options)};
            }

            SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
        }

    private:
        using Mask = std::shared_ptr<const TextMask>;
        using Sampler = std::unique_ptr<SDL_GPUSampler, GPUDeleter<SDL_GPUSampler, SDL_ReleaseGPUSampler>>;

        static constexpr std::array Filters{TextureFilter::Nearest, TextureFilter::Linear};
        static constexpr std::array Wraps{TextureWrap::Clamp, TextureWrap::Repeat};

        [[nodiscard]] static constexpr auto samplerIndex(TextureOptions options) noexcept -> std::size_t
        {
            return (std::size_t{std::to_underlying(options.filter)} * std::size(Wraps)) + std::to_underlying(options.wrap);
        }

        [[nodiscard]] auto sampler(TextureOptions options) const noexcept -> SDL_GPUSampler*
        {
            return samplers_[samplerIndex(options)].get();
        }

        [[nodiscard]] auto createSamplers(SDL_GPUDevice* device) -> std::expected<void, Error>
        {
            for (const auto filter : Filters)
            {
                for (const auto wrap : Wraps)
                {
                    auto& slot = samplers_[samplerIndex({.filter = filter, .wrap = wrap})];

                    if (slot)
                    {
                        continue;
                    }

                    SDL_GPUSamplerCreateInfo info{};
                    info.min_filter = info.mag_filter = filter == TextureFilter::Linear ? SDL_GPU_FILTER_LINEAR : SDL_GPU_FILTER_NEAREST;
                    info.address_mode_u = info.address_mode_v =
                        wrap == TextureWrap::Repeat ? SDL_GPU_SAMPLERADDRESSMODE_REPEAT : SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
                    slot = Sampler{SDL_CreateGPUSampler(device, &info), {device}};

                    if (!slot)
                    {
                        return SDLError(ErrorCode::PresentationFailed, "SDL_CreateGPUSampler");
                    }
                }
            }

            return {};
        }

        std::array<Sampler, std::size(Filters) * std::size(Wraps)> samplers_;
        // A label or a retained frame keeps its mask alive. The cache itself does not.
        std::map<std::weak_ptr<const TextMask>, GPUTexture, std::owner_less<>> masks_;
    };
}
