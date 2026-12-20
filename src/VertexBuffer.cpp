module;

#include <SDL3/SDL.h>

module fungl:vertex_buffer;

import std;
import :error;
import :gpu_deleter;
import :graphics;
import :sdl_error;

namespace fungl::detail
{
    // TriangleRenderer stores the vertex buffer by value in the renderer partition.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    class VertexBuffer
    {
    public:
        // Upload the draw list directly, with no per-vertex repacking.
        [[nodiscard]] auto upload(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, std::span<const Triangle> triangles)
            -> std::expected<void, Error>
        {
            static_assert(std::is_trivially_copyable_v<Triangle>);
            static_assert(sizeof(Triangle) == sizeof(Vertex) * std::tuple_size_v<Triangle>);

            if (std::size(triangles) > MaxTriangles)
            {
                return std::unexpected{
                    Error{.code = ErrorCode::PresentationFailed, .message = "Triangle batch exceeds the SDL GPU buffer size limit"}};
            }

            if (auto result = reserve(device, std::size(triangles)); !result)
            {
                return result;
            }

            // Cycle both resources so earlier submissions can finish using their data.
            auto* mapped = SDL_MapGPUTransferBuffer(device, transfer_.get(), true);

            if (mapped == nullptr)
            {
                return SDLError(ErrorCode::PresentationFailed, "SDL_MapGPUTransferBuffer");
            }

            std::memcpy(mapped, std::data(triangles), triangles.size_bytes());
            SDL_UnmapGPUTransferBuffer(device, transfer_.get());

            const CopyPass pass{SDL_BeginGPUCopyPass(commands), SDL_EndGPUCopyPass};

            if (!pass)
            {
                return SDLError(ErrorCode::PresentationFailed, "SDL_BeginGPUCopyPass");
            }

            const SDL_GPUTransferBufferLocation source{.transfer_buffer = transfer_.get(), .offset = 0};
            const SDL_GPUBufferRegion destination{.buffer = buffer_.get(), .offset = 0, .size = static_cast<Uint32>(triangles.size_bytes())};
            SDL_UploadToGPUBuffer(pass.get(), &source, &destination, true);
            return {};
        }

        auto bind(SDL_GPURenderPass* pass) const noexcept -> void
        {
            const SDL_GPUBufferBinding binding{.buffer = buffer_.get(), .offset = 0};
            SDL_BindGPUVertexBuffers(pass, 0, &binding, 1);
        }

    private:
        using Buffer = std::unique_ptr<SDL_GPUBuffer, GPUDeleter<SDL_GPUBuffer, SDL_ReleaseGPUBuffer>>;
        using CopyPass = std::unique_ptr<SDL_GPUCopyPass, decltype(&SDL_EndGPUCopyPass)>;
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
