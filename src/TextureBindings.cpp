module;

#include <SDL3/SDL.h>

module fungl:texture_bindings;

import std;
import :error;
import :gpu_deleter;
import :sdl_deleter;
import :sdl_error;
import :staging_buffers;
import :text_mask;
import :texture_resource;
import :material_run;
import :texture_upload;

namespace fungl::detail
{
    // TriangleRenderer stores these bindings by value in the renderer partition.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    class TextureBindings
    {
    public:
        [[nodiscard]] auto prepare(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, std::span<const MaterialRun> runs)
            -> std::expected<void, Error>
        {
#ifdef FUNGL_RENDER_STATS
            created_ = 0;
#endif

            // A retained entry can change textures, so never leave a combination for later.
            if (std::ranges::any_of(runs, [](const MaterialRun& run) { return run.analytic() == nullptr; }))
            {
                if (auto created = createSamplers(device); !created)
                {
                    return created;
                }
            }

            // Sprites already own their GPU texture. Only text needs a per-target upload.
            const auto isNew = [this](const MaterialRun& run)
            {
                const auto* mask = std::get_if<Mask>(&run.source);
                return mask != nullptr && !masks_.contains(*mask);
            };
            const auto first = std::ranges::find_if(runs, isNew);

            // Most frames have no new text. An empty map can already allocate.
            if (first == std::end(runs))
            {
                return {};
            }

            MaskTextures added;

            for (const auto& run : std::ranges::subrange{first, std::end(runs)} | std::views::filter(isNew))
            {
                const auto& mask = std::get<Mask>(run.source);

                if (added.contains(mask))
                {
                    continue;
                }

                auto texture = takeTexture(device, *mask);

                if (!texture)
                {
                    return std::unexpected{std::move(texture.error())};
                }

                added.emplace(mask, std::move(*texture));
            }

            if (auto uploaded = upload(device, commands, added); !uploaded)
            {
                return uploaded;
            }

            // discardUnused() must not throw, so make room for every texture here.
            spare_.reserve(std::size(spare_) + std::size(masks_) + std::size(added));
            masks_.merge(added);
            return {};
        }

        // prepare() reserves one slot per live mask, so moving the discarded
        // textures into spare_ cannot take vector's allocating growth path.
        // NOLINTNEXTLINE(bugprone-exception-escape)
        auto discardUnused() noexcept -> void
        {
            const auto unused = [](const auto& item) { return item.first.expired(); };
            // All text can change at once, so allow one spare texture for each mask of the last frame.
            const auto limit = std::max(MinSpareTextures, std::size(masks_));
            std::ranges::move(masks_ | std::views::filter(unused) | std::views::values, std::back_inserter(spare_));
            std::erase_if(masks_, unused);

            // Release the oldest once there is less text.
            if (std::size(spare_) > limit)
            {
                spare_.erase(std::begin(spare_), std::end(spare_) - static_cast<std::ptrdiff_t>(limit));
            }
        }

        auto bind(SDL_GPURenderPass* pass, const MaterialRun& run) const -> void
        {
            SDL_GPUTextureSamplerBinding binding{};

            if (const auto* mask = std::get_if<Mask>(&run.source))
            {
                const auto filter = (*mask)->nearest ? TextureFilter::Nearest : TextureFilter::Linear;
                binding = {.texture = masks_.find(*mask)->second.texture.get(), .sampler = sampler({.filter = filter})};
            }
            else if (const auto* texture = run.texture())
            {
                binding = {.texture = texture->texture.get(), .sampler = sampler(texture->options)};
            }

            SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
        }

#ifdef FUNGL_RENDER_STATS
        // Textures that the last call to prepare() created for text.
        [[nodiscard]] auto created() const noexcept -> std::size_t
        {
            return created_;
        }

        [[nodiscard]] auto stagingBytes() const noexcept -> std::array<std::size_t, 2>
        {
            return staging_.sizes();
        }
#endif

    private:
#ifdef FUNGL_RENDER_STATS
        std::size_t created_{};
#endif
        using Mask = std::shared_ptr<const TextMask>;
        using Sampler = std::unique_ptr<SDL_GPUSampler, GPUDeleter<SDL_GPUSampler, SDL_ReleaseGPUSampler>>;
        using TextureSize = std::pair<Uint32, Uint32>;

        struct MaskTexture
        {
            GPUTexture texture;
            TextureSize size;
        };

        using MaskTextures = std::map<std::weak_ptr<const TextMask>, MaskTexture, std::owner_less<>>;

        static constexpr std::size_t MinSpareTextures = 64;

        [[nodiscard]] static auto uploadFor(const TextMask& mask) noexcept -> TextureUpload<std::uint8_t>
        {
            return {.size = mask.size, .region = {.width = mask.size.width, .height = mask.size.height}, .pixels = std::span{mask.pixels}};
        }

        // Direct3D 12 copies textures from offsets that are multiples of 512 bytes.
        [[nodiscard]] static auto stagingSize(const TextureUpload<std::uint8_t>& upload) noexcept -> Uint32
        {
            constexpr Uint32 alignment = 512;
            return (upload.bytes() + alignment - 1) / alignment * alignment;
        }

        [[nodiscard]] auto takeTexture(SDL_GPUDevice* device, const TextMask& mask) -> std::expected<MaskTexture, Error>
        {
            constexpr auto code = ErrorCode::PresentationFailed;

            if (auto valid = ValidateTextureSize(mask.size, code); !valid)
            {
                return std::unexpected{std::move(valid.error())};
            }

            const TextureSize size{uploadFor(mask).width(), static_cast<Uint32>(mask.size.height)};

            // A label that changes tends to keep its size, so start with the texture that was discarded last.
            const auto candidates = std::views::reverse(spare_);

            if (const auto found = std::ranges::find(candidates, size, &MaskTexture::size); found != std::end(candidates))
            {
                std::swap(*found, spare_.back());
                auto result = std::move(spare_.back());
                spare_.pop_back();
                return result;
            }

            SDL_GPUTextureCreateInfo info{};
            info.type = SDL_GPU_TEXTURETYPE_2D;
            info.format = SDL_GPU_TEXTUREFORMAT_R8_UNORM;
            info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
            info.width = size.first;
            info.height = size.second;
            info.layer_count_or_depth = 1;
            info.num_levels = 1;
            GPUTexture texture{SDL_CreateGPUTexture(device, &info), {device}};

            if (!texture)
            {
                return SDLError(code, "SDL_CreateGPUTexture");
            }

#ifdef FUNGL_RENDER_STATS
            ++created_;
#endif
            return MaskTexture{.texture = std::move(texture), .size = size};
        }

        // Creating a staging buffer for every mask would dominate the frame. Write the new masks of a layer
        // through one buffer that later layers and frames use again.
        [[nodiscard]] auto upload(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, const MaskTextures& added) -> std::expected<void, Error>
        {
            constexpr auto code = ErrorCode::PresentationFailed;
            std::size_t bytes{};

            for (const auto& mask : std::views::keys(added))
            {
                bytes += stagingSize(uploadFor(*mask.lock()));
            }

            if (bytes == 0)
            {
                return {};
            }

            if (bytes > std::numeric_limits<Uint32>::max())
            {
                return std::unexpected{Error{.code = code, .message = "Text in this frame exceeds the upload limit"}};
            }

            const auto staging = staging_.get(device, static_cast<Uint32>(bytes), code);

            if (!staging)
            {
                return std::unexpected{staging.error()};
            }

            auto* mapped = static_cast<Uint8*>(SDL_MapGPUTransferBuffer(device, *staging, true));

            if (mapped == nullptr)
            {
                return SDLError(code, "SDL_MapGPUTransferBuffer");
            }

            const std::span buffer{mapped, bytes};
            Uint32 offset{};

            for (const auto& mask : std::views::keys(added))
            {
                const auto source = mask.lock();
                const auto pixels = uploadFor(*source);
                pixels.writeRows(buffer.subspan(offset, pixels.bytes()));
                offset += stagingSize(pixels);
            }

            SDL_UnmapGPUTransferBuffer(device, *staging);
            const CopyPass pass{SDL_BeginGPUCopyPass(commands)};

            if (!pass)
            {
                return SDLError(code, "SDL_BeginGPUCopyPass");
            }

            offset = 0;

            for (const auto& [mask, target] : added)
            {
                const auto source = mask.lock();
                const auto pixels = uploadFor(*source);
                const auto [width, height] = target.size;
                const SDL_GPUTextureTransferInfo from{
                    .transfer_buffer = *staging, .offset = offset, .pixels_per_row = pixels.pitch(), .rows_per_layer = height};
                const SDL_GPUTextureRegion to{
                    .texture = target.texture.get(), .mip_level = 0, .layer = 0, .x = 0, .y = 0, .z = 0, .w = width, .h = height, .d = 1};
                // Cycle, so that this copy does not wait for a frame that still samples the previous mask.
                SDL_UploadToGPUTexture(pass.get(), &from, &to, true);
                offset += stagingSize(pixels);
            }

            return {};
        }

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
        MaskTextures masks_;
        std::vector<MaskTexture> spare_;
        StagingBuffers staging_;
    };
}
