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
        [[nodiscard]] auto prepare(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, std::span<const MaterialRun> runs, bool raw)
            -> std::expected<void, Error>
        {
            const auto isNew = [this](const MaterialRun& run)
            {
                const auto* shape = run.analytic();
                return shape != nullptr && shape->path && !buffers_.contains(shape->path);
            };
            const auto first = std::ranges::find_if(runs, isNew);

            if (first == std::end(runs))
            {
                return {};
            }

            // The DXIL shader uses a raw buffer with a byte offset. The other
            // shaders bind one structured buffer per path and start at record zero.
            packed_ = raw;
            Buffers added;
            Uint32 bytes{};

            for (const auto& run : std::ranges::subrange{first, std::end(runs)})
            {
                // A previous page in this layer can already have uploaded the path.
                if (!isNew(run) || added.contains(run.analytic()->path))
                {
                    continue;
                }

                const auto& records = run.analytic()->path;
                const auto count = std::span{*records}.size_bytes();

                if (count == 0 || count > std::numeric_limits<Uint32>::max())
                {
                    return std::unexpected{Error{.code = ErrorCode::PresentationFailed, .message = "Invalid path buffer size"}};
                }

                // Limit how much unrelated data one long-lived path can keep
                // resident. A path larger than a page gets its own buffer.
                if (bytes != 0 && (count > PageSize || bytes > PageSize - count))
                {
                    if (auto result = upload(device, commands, added, bytes); !result)
                    {
                        return result;
                    }

                    bytes = 0;
                }

                const auto size = static_cast<Uint32>(count);
                added.emplace(records, Binding{.buffer = nullptr, .offset = bytes, .size = size});
                bytes += size;
            }

            return upload(device, commands, added, bytes);
        }

        [[nodiscard]] auto bind(SDL_GPURenderPass* pass, const std::shared_ptr<const PathRecords>& records) const -> std::optional<Uint32>
        {
            const auto& binding = buffers_.find(records)->second;
            auto* const buffer = binding.buffer->storage.get();
            SDL_BindGPUFragmentStorageBuffers(pass, 0, &buffer, 1);
            return packed_ ? std::optional{binding.offset} : std::nullopt;
        }

        // Only keep unused buffers for the next frame. A large, temporary set
        // of paths should not leave its storage on the render target indefinitely.
        // NOLINTNEXTLINE(bugprone-exception-escape)
        auto discardUnused() noexcept -> void
        {
            spare_.clear();

            for (auto it = std::begin(buffers_); it != std::end(buffers_);)
            {
                if (it->first.expired())
                {
                    // Only the last binding can return a shared page.
                    if (it->second.buffer.use_count() == 1)
                    {
                        spare_.push_back(std::move(it->second.buffer));
                    }

                    it = buffers_.erase(it);
                }
                else
                {
                    ++it;
                }
            }
        }

        auto clear() noexcept -> void
        {
            buffers_.clear();
            spare_.clear();
            staging_ = {};
        }

    private:
        static constexpr Uint32 PageSize = 64 * 1024;

        struct Buffer
        {
            GPUBuffer storage;
            Uint32 capacity;
        };

        struct Binding
        {
            std::shared_ptr<Buffer> buffer;
            Uint32 offset;
            Uint32 size;
        };

        using Buffers = std::map<std::weak_ptr<const PathRecords>, Binding, std::owner_less<>>;

        [[nodiscard]] auto upload(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, Buffers& added, Uint32 bytes) -> std::expected<void, Error>
        {
            // Reserve here so discarding every live binding in setFrame cannot allocate.
            spare_.reserve(std::size(buffers_) + std::size(added));

            // Direct3D 12 uses a committed resource per storage buffer. Share
            // one raw buffer and select each path with a byte offset at draw time.
            std::shared_ptr<Buffer> page;

            for (auto& binding : std::views::values(added))
            {
                if (!packed_ || !page)
                {
                    auto buffer = takeBuffer(device, packed_ ? std::max(PageSize, bytes) : binding.size);

                    if (!buffer)
                    {
                        return std::unexpected{std::move(buffer.error())};
                    }

                    page = std::move(*buffer);
                }

                binding.buffer = page;
            }

            if (auto result = stage(device, commands, added, bytes); !result)
            {
                return result;
            }

            buffers_.merge(added);
            return {};
        }

        // Map one transfer buffer per batch, including on the structured-buffer backends.
        [[nodiscard]] auto stage(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, const Buffers& added, Uint32 bytes)
            -> std::expected<void, Error>
        {
            // Each shader record consists of two consecutive float4 values.
            constexpr auto floatsPerRecord = 8;
            static_assert(std::is_trivially_copyable_v<PathRecords::value_type>);
            static_assert(sizeof(PathRecords::value_type) == floatsPerRecord * sizeof(float));
            constexpr auto code = ErrorCode::PresentationFailed;
            auto staging = staging_.get(device, bytes, code);

            if (!staging)
            {
                return std::unexpected{std::move(staging.error())};
            }

            auto* mapped = static_cast<std::byte*>(SDL_MapGPUTransferBuffer(device, *staging, true));

            if (mapped == nullptr)
            {
                return SDLError(code, "SDL_MapGPUTransferBuffer");
            }

            // The material runs keep the records alive until all copies are recorded.
            const std::span destination{mapped, bytes};

            for (const auto& [key, binding] : added)
            {
                const auto records = key.lock();
                std::memcpy(std::data(destination.subspan(binding.offset, binding.size)), std::data(*records), binding.size);
            }

            SDL_UnmapGPUTransferBuffer(device, *staging);
            const CopyPass pass{SDL_BeginGPUCopyPass(commands)};

            if (!pass)
            {
                return SDLError(code, "SDL_BeginGPUCopyPass");
            }

            const auto copy = [&](Uint32 offset, const SDL_GPUBufferRegion& to)
            {
                const SDL_GPUTransferBufferLocation from{.transfer_buffer = *staging, .offset = offset};
                // Replace all active records. Cycle if a previous frame still reads this buffer.
                SDL_UploadToGPUBuffer(pass.get(), &from, &to, true);
            };

            if (packed_)
            {
                copy(0, {.buffer = std::begin(added)->second.buffer->storage.get(), .offset = 0, .size = bytes});
                return {};
            }

            for (const auto& binding : std::views::values(added))
            {
                copy(binding.offset, {.buffer = binding.buffer->storage.get(), .offset = 0, .size = binding.size});
            }

            return {};
        }

        [[nodiscard]] auto takeBuffer(SDL_GPUDevice* device, Uint32 bytes) -> std::expected<std::shared_ptr<Buffer>, Error>
        {
            // The shader reads only the active edges and stops. Allow smaller
            // replacements without pinning a large buffer to a tiny path.
            const auto fits = [bytes](const auto& buffer) { return buffer->capacity >= bytes && buffer->capacity / 2 < bytes; };
            const auto candidates = std::views::reverse(spare_);

            if (const auto found = std::ranges::find_if(candidates, fits); found != std::end(candidates))
            {
                std::swap(*found, spare_.back());
                auto buffer = std::move(spare_.back());
                spare_.pop_back();
                return buffer;
            }

            const SDL_GPUBufferCreateInfo info{.usage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, .size = bytes, .props = 0};
            GPUBuffer storage{SDL_CreateGPUBuffer(device, &info), {device}};

            if (!storage)
            {
                return SDLError(ErrorCode::PresentationFailed, "SDL_CreateGPUBuffer");
            }

            return std::make_shared<Buffer>(Buffer{.storage = std::move(storage), .capacity = bytes});
        }

        // A prepared path or a retained frame owns its records. The cache itself does not.
        bool packed_{};
        Buffers buffers_;
        std::vector<std::shared_ptr<Buffer>> spare_;
        StagingBuffers staging_;
    };
}
