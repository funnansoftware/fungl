module;

#include <SDL3/SDL.h>

module fungl:staging_buffers;

import std;
import :error;
import :texture_upload;

namespace fungl::detail
{
    // SDL keeps a copy of a staging buffer for every upload in flight. Small uploads use a second
    // buffer, so a single large upload does not multiply their memory.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    class StagingBuffers
    {
    public:
        // Return a buffer with room for an upload.
        [[nodiscard]] auto get(SDL_GPUDevice* device, Uint32 bytes, ErrorCode code) -> std::expected<SDL_GPUTransferBuffer*, Error>
        {
            auto& [large, little] = buffers_;
            auto& buffer = bytes < large.bytes / 4 ? little : large;

            if (bytes > buffer.bytes)
            {
                auto transfer = CreateTextureTransfer(device, bytes, code);

                if (!transfer)
                {
                    return std::unexpected{std::move(transfer.error())};
                }

                buffer = {.transfer = std::move(*transfer), .bytes = bytes};
            }

            return buffer.transfer.get();
        }

        // Bytes in the buffers for large and small uploads.
        [[nodiscard]] auto sizes() const noexcept -> std::array<std::size_t, 2>
        {
            const auto& [large, little] = buffers_;
            return {large.bytes, little.bytes};
        }

    private:
        struct Buffer
        {
            GPUTransfer transfer;
            Uint32 bytes{};
        };

        std::array<Buffer, 2> buffers_;
    };
}
