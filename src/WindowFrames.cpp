module;

#include <SDL3/SDL.h>

module fungl:window_frames;

import std;
import :error;
import :sdl_error;
import :size;
import :texture_upload;

namespace fungl::detail
{
    // SDL swapchain textures are write-only. Render into a readable target and
    // keep the previous one available until the new presentation succeeds.
    // The surface owns these frames and passes them to the renderer partition.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    struct WindowFrames
    {
        Size size;
        GPUTexture displayed;
        GPUTexture spare;

        [[nodiscard]] auto acquire(SDL_GPUDevice* device, SDL_GPUTextureFormat format, Size pixels) -> std::expected<GPUTexture, Error>
        {
            if (pixels == size && spare)
            {
                return std::move(spare);
            }

            constexpr auto code = ErrorCode::PresentationFailed;

            if (auto valid = ValidateTextureSize(pixels, code); !valid)
            {
                return std::unexpected{std::move(valid.error())};
            }

            // On resize only the displayed texture needs to survive the allocation.
            spare.reset();
            return CreateColorTarget(device, format, pixels, code);
        }

        [[nodiscard]] auto present(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* swapchain, GPUTexture frame, Size pixels)
            -> std::expected<bool, Error>
        {
            SDL_GPUBlitInfo blit{};
            blit.source.texture = frame.get();
            blit.source.w = static_cast<Uint32>(pixels.width);
            blit.source.h = static_cast<Uint32>(pixels.height);
            blit.destination = blit.source;
            blit.destination.texture = swapchain;
            blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
            blit.filter = SDL_GPU_FILTER_NEAREST;
            SDL_BlitGPUTexture(commands, &blit);

            if (!SDL_SubmitGPUCommandBuffer(commands))
            {
                return SDLError(ErrorCode::PresentationFailed, "SDL_SubmitGPUCommandBuffer");
            }

            spare = pixels == size ? std::move(displayed) : GPUTexture{};
            displayed = std::move(frame);
            size = pixels;
            return true;
        }
    };
}
