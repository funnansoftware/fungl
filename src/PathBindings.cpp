module;

#include <SDL3/SDL.h>

module fungl:path_bindings;

import std;
import :error;
import :gpu_deleter;
import :material_run;
import :point;
import :sdl_deleter;
import :sdl_error;
import :staging_buffers;

namespace fungl::detail
{
    // TriangleRenderer stores these bindings by value in the renderer partition.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    class PathBindings
    {
    public:
        [[nodiscard]] auto prepare(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, const std::shared_ptr<const PathRecords>& records)
            -> std::expected<void, Error>
        {
            if (buffers_.contains(records))
            {
                return {};
            }

            constexpr auto code = ErrorCode::PresentationFailed;

            if (!records || std::empty(*records))
            {
                return std::unexpected{Error{.code = code, .message = "Path buffer has no records"}};
            }

            // Each shader record consists of two consecutive float4 values.
            constexpr auto floatsPerRecord = 8;
            static_assert(std::is_trivially_copyable_v<PathRecords::value_type>);
            static_assert(sizeof(PathRecords::value_type) == floatsPerRecord * sizeof(float));
            const auto source = std::as_bytes(std::span{*records});

            if (std::size(source) > std::numeric_limits<Uint32>::max())
            {
                return std::unexpected{Error{.code = code, .message = "Path data exceeds the SDL GPU buffer size limit"}};
            }

            const auto bytes = static_cast<Uint32>(std::size(source));
            const SDL_GPUBufferCreateInfo info{.usage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, .size = bytes, .props = 0};
            GPUBuffer buffer{SDL_CreateGPUBuffer(device, &info), {device}};

            if (!buffer)
            {
                return SDLError(code, "SDL_CreateGPUBuffer");
            }

            auto staging = staging_.get(device, bytes, code);

            if (!staging)
            {
                return std::unexpected{std::move(staging.error())};
            }

            auto* mapped = SDL_MapGPUTransferBuffer(device, *staging, true);

            if (mapped == nullptr)
            {
                return SDLError(code, "SDL_MapGPUTransferBuffer");
            }

            std::memcpy(mapped, std::data(source), bytes);
            SDL_UnmapGPUTransferBuffer(device, *staging);
            const CopyPass pass{SDL_BeginGPUCopyPass(commands)};

            if (!pass)
            {
                return SDLError(code, "SDL_BeginGPUCopyPass");
            }

            const SDL_GPUTransferBufferLocation from{.transfer_buffer = *staging, .offset = 0};
            const SDL_GPUBufferRegion to{.buffer = buffer.get(), .offset = 0, .size = bytes};
            SDL_UploadToGPUBuffer(pass.get(), &from, &to, false);
            buffers_.emplace(records, std::move(buffer));
            return {};
        }

        auto bind(SDL_GPURenderPass* pass, const std::shared_ptr<const PathRecords>& records) const -> void
        {
            auto* const buffer = buffers_.find(records)->second.get();
            SDL_BindGPUFragmentStorageBuffers(pass, 0, &buffer, 1);
        }

        auto discardUnused() noexcept -> void
        {
            std::erase_if(buffers_, [](const auto& item) { return item.first.expired(); });
        }

        auto clear() noexcept -> void
        {
            buffers_.clear();
            staging_ = {};
        }

    private:
        // A prepared path or a retained frame owns its records. The cache itself does not.
        std::map<std::weak_ptr<const PathRecords>, GPUBuffer, std::owner_less<>> buffers_;
        StagingBuffers staging_;
    };
}
