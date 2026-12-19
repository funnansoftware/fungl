module;

#include <SDL3/SDL.h>
#ifdef __EMSCRIPTEN__
#include "triangleWgsl.h"
#else
#include "fragmentDxil.h"
#include "fragmentSpirv.h"
#include "vertexDxil.h"
#include "vertexSpirv.h"
#endif

module fungl:renderer;
import :error;
import :graphics;
import std;

namespace fungl::detail
{
    [[nodiscard]] auto sdlError(ErrorCode code, std::string_view operation) -> std::unexpected<Error>
    {
        // Copy SDL's diagnostic before cleanup can overwrite it.
        return std::unexpected{Error{code, std::format("{} failed: {}", operation, SDL_GetError())}};
    }

    template <typename T, auto Release>
        requires std::invocable<decltype(Release), SDL_GPUDevice*, T*>
    struct GPUDeleter
    {
        SDL_GPUDevice* device;

        auto operator()(T* resource) const noexcept -> void
        {
            Release(device, resource);
        }
    };

    using Shader = std::unique_ptr<SDL_GPUShader, GPUDeleter<SDL_GPUShader, SDL_ReleaseGPUShader>>;
    using Pipeline = std::unique_ptr<SDL_GPUGraphicsPipeline, GPUDeleter<SDL_GPUGraphicsPipeline, SDL_ReleaseGPUGraphicsPipeline>>;
    using CommandBuffer = std::unique_ptr<SDL_GPUCommandBuffer, decltype(&SDL_CancelGPUCommandBuffer)>;
    using RenderPass = std::unique_ptr<SDL_GPURenderPass, decltype(&SDL_EndGPURenderPass)>;

#ifdef __EMSCRIPTEN__
    constexpr auto shaderFormats = SDL_GPU_SHADERFORMAT_WGSL;
#else
    constexpr auto shaderFormats = SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXIL;
#endif

    [[nodiscard]] auto createShader(SDL_GPUDevice* device, SDL_GPUShaderStage stage) -> std::expected<Shader, Error>
    {
        const bool vertex = stage == SDL_GPU_SHADERSTAGE_VERTEX;
        SDL_GPUShaderCreateInfo info{};
#ifdef __EMSCRIPTEN__
        info.code = std::data(triangleWgsl);
        info.code_size = std::size(triangleWgsl);
        info.format = SDL_GPU_SHADERFORMAT_WGSL;
#else
        const bool useSpirv = (SDL_GetGPUShaderFormats(device) & SDL_GPU_SHADERFORMAT_SPIRV) != 0;
        using Bytecode = std::span<const Uint8>;
        const auto spirv = vertex ? Bytecode{vertexSpirv} : Bytecode{fragmentSpirv};
        const auto dxil = vertex ? Bytecode{vertexDxil} : Bytecode{fragmentDxil};
        const auto code = useSpirv ? spirv : dxil;
        info.code = std::data(code);
        info.code_size = std::size(code);
        info.format = useSpirv ? SDL_GPU_SHADERFORMAT_SPIRV : SDL_GPU_SHADERFORMAT_DXIL;
#endif
        info.entrypoint = vertex ? "vertexMain" : "fragmentMain";
        info.stage = stage;
        info.num_uniform_buffers = vertex ? 1 : 0;

        Shader shader{SDL_CreateGPUShader(device, &info), {device}};
        if (!shader)
        {
            return sdlError(ErrorCode::ShaderCreationFailed, "SDL_CreateGPUShader");
        }
        return shader;
    }

    [[nodiscard]] auto createPipeline(SDL_GPUDevice* device, SDL_Window* window) -> std::expected<Pipeline, Error>
    {
        auto vertex = createShader(device, SDL_GPU_SHADERSTAGE_VERTEX);
        if (!vertex)
        {
            return std::unexpected{std::move(vertex.error())};
        }
        auto fragment = createShader(device, SDL_GPU_SHADERSTAGE_FRAGMENT);
        if (!fragment)
        {
            return std::unexpected{std::move(fragment.error())};
        }

        SDL_GPUColorTargetDescription target{};
        target.format = SDL_GetGPUSwapchainTextureFormat(device, window);
        target.blend_state.enable_blend = true;
        target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
        target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;

        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader = vertex->get();
        info.fragment_shader = fragment->get();
        info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.target_info.color_target_descriptions = &target;
        info.target_info.num_color_targets = 1;

        Pipeline pipeline{SDL_CreateGPUGraphicsPipeline(device, &info), {device}};
        if (!pipeline)
        {
            return sdlError(ErrorCode::PipelineCreationFailed, "SDL_CreateGPUGraphicsPipeline");
        }
        return pipeline;
    }

    auto drawTriangle(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* pass, Size size, const Triangle& triangle) noexcept -> void
    {
        // Triangle.slang reads two four-component vectors per vertex.
        struct GPUVertex
        {
            float x, y, z, w;
            Color color;
        };

        static_assert(sizeof(GPUVertex) == 32);

        constexpr Uint32 vertexCount = std::tuple_size_v<Triangle>;
        std::array<GPUVertex, vertexCount> vertices{};
        const auto scaleX = 2.0f / static_cast<float>(size.width);
        const auto scaleY = 2.0f / static_cast<float>(size.height);
        for (std::size_t i = 0; i < std::size(triangle); ++i)
        {
            const auto& v = triangle[i];
            vertices[i] = {v.x * scaleX - 1.0f, 1.0f - v.y * scaleY, 0.0f, 1.0f, v.color};
        }
        SDL_PushGPUVertexUniformData(commands, 0, std::data(vertices), sizeof(vertices));
        SDL_DrawGPUPrimitives(pass, vertexCount, 1, 0, 0);
    }

    [[nodiscard]] auto present(SDL_GPUDevice* device, SDL_Window* window, SDL_GPUGraphicsPipeline* pipeline, Size size, Color clearColor,
                               std::span<const Triangle> triangles) -> std::expected<void, Error>
    {
        CommandBuffer commands{SDL_AcquireGPUCommandBuffer(device), SDL_CancelGPUCommandBuffer};
        if (!commands)
        {
            return sdlError(ErrorCode::PresentationFailed, "SDL_AcquireGPUCommandBuffer");
        }

        SDL_GPUColorTargetInfo target{};
        if (!SDL_WaitAndAcquireGPUSwapchainTexture(commands.get(), window, &target.texture, nullptr, nullptr))
        {
            return sdlError(ErrorCode::PresentationFailed, "SDL_WaitAndAcquireGPUSwapchainTexture");
        }

        // After acquisition SDL requires submission even if recording fails.
        commands.get_deleter() = SDL_SubmitGPUCommandBuffer;

        // A minimized window may have no drawable texture. Still retire the command buffer.
        if (target.texture && size.width > 0 && size.height > 0)
        {
            target.clear_color = {clearColor.r, clearColor.g, clearColor.b, clearColor.a};
            target.load_op = SDL_GPU_LOADOP_CLEAR;
            target.store_op = SDL_GPU_STOREOP_STORE;
            const RenderPass pass{SDL_BeginGPURenderPass(commands.get(), &target, 1, nullptr), SDL_EndGPURenderPass};
            if (!pass)
            {
                return sdlError(ErrorCode::PresentationFailed, "SDL_BeginGPURenderPass");
            }
            SDL_BindGPUGraphicsPipeline(pass.get(), pipeline);
            for (const auto& triangle : triangles)
            {
                drawTriangle(commands.get(), pass.get(), size, triangle);
            }
        }

        if (!SDL_SubmitGPUCommandBuffer(commands.release()))
        {
            return sdlError(ErrorCode::PresentationFailed, "SDL_SubmitGPUCommandBuffer");
        }
        return {};
    }
}
