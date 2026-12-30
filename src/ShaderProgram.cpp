module;

#include <SDL3/SDL.h>

module fungl:shader_program;

import std;
import :blend_mode;
import :gpu_deleter;
import :shader_binding;

namespace fungl::detail
{
    // The renderer and shader partitions must share this type to validate pass compatibility.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    struct ShaderTarget
    {
        SDL_GPUTextureFormat format{};
        SDL_GPUSampleCount samples{SDL_GPU_SAMPLECOUNT_1};

        constexpr auto operator==(const ShaderTarget&) const noexcept -> bool = default;
    };

    using Pipeline = std::unique_ptr<SDL_GPUGraphicsPipeline, GPUDeleter<SDL_GPUGraphicsPipeline, SDL_ReleaseGPUGraphicsPipeline>>;

    // One input has a pipeline for every blend mode. They are created together.
    using BlendPipelines = std::array<Pipeline, BlendModeCount>;
    // Indexed by BlendMode, then ShaderInput.
    using PipelineTable = std::array<std::array<Pipeline, 3>, BlendModeCount>;

    // The renderer and Shader store pipelines from different partitions.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    inline auto StorePipelines(PipelineTable& table, ShaderInput input, BlendPipelines pipelines) noexcept -> void
    {
        for (auto&& [row, pipeline] : std::views::zip(table, pipelines))
        {
            row[std::to_underlying(input)] = std::move(pipeline);
        }
    }

    // Shader and the renderer share programs across module partitions.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    struct ShaderProgram
    {
        // Retain the shared context until all pipelines have been released.
        std::shared_ptr<SDL_GPUDevice> device;
        ShaderTarget target{};
        PipelineTable pipelines;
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
