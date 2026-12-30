module;

#include <SDL3/SDL.h>

module fungl:vertex_buffer;

import std;
import :error;
import :gpu_deleter;
import :graphics;
import :render_snapshot;
import :sdl_deleter;
import :sdl_error;

namespace fungl::detail
{
    // TriangleRenderer stores the vertex buffer by value in the renderer partition.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    class VertexBuffer
    {
    public:
        [[nodiscard]] auto upload(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, std::span<const Triangle> triangles)
            -> std::expected<void, Error>
        {
            const std::array ranges{Range{.first = 0, .end = std::size(triangles)}};
            return stage(device, commands, std::size(triangles), ranges,
                         [&](std::span<std::byte> mapped) { std::memcpy(std::data(mapped), std::data(triangles), triangles.size_bytes()); });
        }

        [[nodiscard]] auto upload(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, const RenderSnapshot& next, std::uint64_t residentRevision)
            -> std::expected<void, Error>
        {
            const auto ranges = changedRanges(next, residentRevision);
#ifdef FUNGL_RENDER_STATS
            uploads_ = 0;
            uploadBytes_ = 0;
#endif

            if (std::empty(ranges))
            {
                return {};
            }

            return stage(device, commands, next.layout->count, ranges,
                         [&](std::span<std::byte> mapped)
                         {
                             for (const auto& range : ranges)
                             {
                                 // Ranges start on a page boundary. Only the last page of a list can be partial.
                                 constexpr auto pageSize = RenderSnapshot::PageSize;
                                 const auto pages = (range.end - range.first + pageSize - 1) / pageSize;
                                 auto destination = mapped.subspan(range.first * sizeof(Triangle));

                                 for (const auto& page : std::span{next.pages}.subspan(range.first / pageSize, pages))
                                 {
                                     const auto source = std::as_bytes(std::span{*page});
                                     std::memcpy(std::data(destination), std::data(source), std::size(source));
                                     destination = destination.subspan(std::size(source));
                                 }
                             }
                         });
        }

        auto bind(SDL_GPURenderPass* pass, std::size_t first = 0) const noexcept -> void
        {
            const SDL_GPUBufferBinding binding{.buffer = buffer_.get(), .offset = static_cast<Uint32>(first * sizeof(Triangle))};
            SDL_BindGPUVertexBuffers(pass, 0, &binding, 1);
        }

#ifdef FUNGL_RENDER_STATS
        [[nodiscard]] auto uploads() const noexcept -> std::size_t
        {
            return uploads_;
        }

        [[nodiscard]] auto uploadBytes() const noexcept -> std::size_t
        {
            return uploadBytes_;
        }
#endif

    private:
#ifdef FUNGL_RENDER_STATS
        std::size_t uploads_{};
        std::size_t uploadBytes_{};
#endif
        struct Range
        {
            std::size_t first;
            std::size_t end;
        };

        [[nodiscard]] static auto changedRanges(const RenderSnapshot& next, std::uint64_t residentRevision) -> std::vector<Range>
        {
            const auto count = next.layout->count;

            // Zero means the buffer has no successful upload for this layout.
            if (residentRevision == 0 || residentRevision > next.revision)
            {
                return {{.first = 0, .end = count}};
            }

            constexpr std::size_t maxGapKiB = 24;
            constexpr auto maxGap = maxGapKiB * 1024 / sizeof(Triangle);
            std::vector<Range> ranges;
            std::size_t covered{};

            for (auto&& [i, revision] : std::views::zip(std::views::iota(0UZ), next.modified))
            {
                if (revision <= residentRevision)
                {
                    continue;
                }

                const auto first = i * RenderSnapshot::PageSize;
                const auto end = std::min(first + RenderSnapshot::PageSize, count);

                if (!std::empty(ranges) && first - ranges.back().end <= maxGap)
                {
                    covered += end - ranges.back().end;
                    ranges.back().end = end;
                }
                else
                {
                    ranges.push_back({.first = first, .end = end});
                    covered += end - first;
                }
            }

            // At 95% coverage a full replacement also lets the driver cycle the destination.
            constexpr std::size_t cleanFractionDenominator = 20;

            if (covered >= count - (count / cleanFractionDenominator))
            {
                return {{.first = 0, .end = count}};
            }

            return ranges;
        }

        template <typename Fill>
        [[nodiscard]] auto stage(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, std::size_t count, std::span<const Range> ranges, Fill fill)
            -> std::expected<void, Error>
        {
            static_assert(std::is_trivially_copyable_v<Triangle>);
            static_assert(sizeof(Triangle) == sizeof(Vertex) * std::tuple_size_v<Triangle>);

            if (count > MaxTriangles)
            {
                return std::unexpected{
                    Error{.code = ErrorCode::PresentationFailed, .message = "Triangle batch exceeds the SDL GPU buffer size limit"}};
            }

            if (auto result = reserve(device, count); !result)
            {
                return result;
            }

            // Cycle the staging buffer even for partial updates.
            auto* mapped = SDL_MapGPUTransferBuffer(device, transfer_.get(), true);

            if (mapped == nullptr)
            {
                return SDLError(ErrorCode::PresentationFailed, "SDL_MapGPUTransferBuffer");
            }

            fill(std::span{static_cast<std::byte*>(mapped), count * sizeof(Triangle)});
            SDL_UnmapGPUTransferBuffer(device, transfer_.get());

            const CopyPass pass{SDL_BeginGPUCopyPass(commands)};

            if (!pass)
            {
                return SDLError(ErrorCode::PresentationFailed, "SDL_BeginGPUCopyPass");
            }

            // Partial writes must preserve the untouched vertices in the resident buffer.
            const bool replace = std::size(ranges) == 1 && ranges.front().first == 0 && ranges.front().end == count;

#ifdef FUNGL_RENDER_STATS
            uploads_ = std::size(ranges);
            uploadBytes_ = 0;
#endif

            for (const auto& range : ranges)
            {
                const auto offset = static_cast<Uint32>(range.first * sizeof(Triangle));
                const auto bytes = static_cast<Uint32>((range.end - range.first) * sizeof(Triangle));
                const SDL_GPUTransferBufferLocation source{.transfer_buffer = transfer_.get(), .offset = offset};
                const SDL_GPUBufferRegion destination{.buffer = buffer_.get(), .offset = offset, .size = bytes};
                SDL_UploadToGPUBuffer(pass.get(), &source, &destination, replace);
#ifdef FUNGL_RENDER_STATS
                uploadBytes_ += bytes;
#endif
            }

            return {};
        }

        using Buffer = std::unique_ptr<SDL_GPUBuffer, GPUDeleter<SDL_GPUBuffer, SDL_ReleaseGPUBuffer>>;
        static constexpr auto MaxTriangles = std::numeric_limits<Uint32>::max() / sizeof(Triangle);

        [[nodiscard]] auto reserve(SDL_GPUDevice* device, std::size_t triangles) -> std::expected<void, Error>
        {
            if (triangles <= capacity_)
            {
                return {};
            }

            const auto capacity = std::min(std::bit_ceil(triangles), MaxTriangles);
            const auto bytes = static_cast<Uint32>(capacity * sizeof(Triangle));
            const SDL_GPUBufferCreateInfo bufferInfo{.usage = SDL_GPU_BUFFERUSAGE_VERTEX, .size = bytes, .props = 0};
            Buffer buffer{SDL_CreateGPUBuffer(device, &bufferInfo), {device}};

            if (!buffer)
            {
                return SDLError(ErrorCode::PresentationFailed, "SDL_CreateGPUBuffer");
            }

            const SDL_GPUTransferBufferCreateInfo transferInfo{.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = bytes, .props = 0};
            GPUTransfer transfer{SDL_CreateGPUTransferBuffer(device, &transferInfo), {device}};

            if (!transfer)
            {
                return SDLError(ErrorCode::PresentationFailed, "SDL_CreateGPUTransferBuffer");
            }

            // Keep the previous pair intact if either allocation fails.
            buffer_ = std::move(buffer);
            transfer_ = std::move(transfer);
            capacity_ = capacity;
            return {};
        }

        Buffer buffer_;
        GPUTransfer transfer_;
        std::size_t capacity_{};
    };
}
