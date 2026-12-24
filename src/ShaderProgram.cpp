module;

#include <SDL3/SDL.h>

module fungl:shader_program;

import std;
import :gpu_deleter;
import :shader_binding;

namespace fungl::detail
{
    using ShaderTarget = SDL_GPUTextureFormat;
    using Pipeline = std::unique_ptr<SDL_GPUGraphicsPipeline, GPUDeleter<SDL_GPUGraphicsPipeline, SDL_ReleaseGPUGraphicsPipeline>>;

    // Shader and the renderer share programs across module partitions.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    struct ShaderProgram
    {
        // Retain the shared context until all three pipelines have been released.
        std::shared_ptr<SDL_GPUDevice> device;
        ShaderTarget target{};
        std::array<Pipeline, 3> pipelines;
        std::size_t parameterSize{};
        bool reorderable{};
    };

    struct BoundShader
    {
        std::shared_ptr<const ShaderProgram> program;
        std::vector<std::byte> parameters;
    };

    struct ShaderAccess
    {
        [[nodiscard]] static auto get(const ShaderBinding& binding) noexcept -> const BoundShader*
        {
            return binding.binding_.get();
        }
    };
}
