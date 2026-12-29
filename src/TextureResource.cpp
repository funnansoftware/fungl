module;

#include <SDL3/SDL.h>

module fungl:texture_resource;

import std;
import :error;
import :gpu_deleter;
import :size;
import :texture;
import :texture_run;
import :texture_upload;

namespace fungl::detail
{
    [[nodiscard]] extern auto ValidateTextureOptions(TextureOptions options) -> std::expected<void, Error>
    {
        // The renderer indexes its samplers by these values.
        if (options.filter > TextureFilter::Linear || options.wrap > TextureWrap::Repeat)
        {
            return std::unexpected{Error{.code = ErrorCode::TextureCreationFailed, .message = "Unknown texture filter or wrap mode"}};
        }

        return {};
    }

    struct TextureResource
    {
        // The alias shares the context's lifetime, even between windows.
        std::shared_ptr<SDL_GPUDevice> device;
        GPUTexture texture;
        Size size;
        TextureOptions options;
        // Render targets have exact dimensions and store premultiplied color.
        bool renderTarget{};
        // Grow only when a larger update needs more staging space.
        GPUTransfer transfer;
        Uint32 transferBytes{};
    };

    // The renderer and retained ordering must agree on when a built-in sprite switches pipelines.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    [[nodiscard]] inline auto IsPremultiplied(const TextureRun* run) noexcept -> bool
    {
        const auto* texture = run != nullptr ? run->texture() : nullptr;
        return texture != nullptr && texture->renderTarget;
    }
}
