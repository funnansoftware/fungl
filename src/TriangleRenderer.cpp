module;

#include <SDL3/SDL.h>
#include <cstddef>
#ifdef __EMSCRIPTEN__
#include "triangleWgsl.h"
#else
#include "fragmentDxil.h"
#include "fragmentSpirv.h"
#include "vertexDxil.h"
#include "vertexSpirv.h"
#endif

module fungl:renderer;
import std;
import :draw_list;
import :error;
import :gpu_deleter;
import :graphics;
import :sdl_error;
import :vertex_buffer;

namespace fungl::detail
{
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

        // Triangle.slang consumes window coordinates at location 0 and RGBA at 1.
        static_assert(std::is_standard_layout_v<Vertex> && sizeof(Vertex) == 6 * sizeof(float));
        constexpr SDL_GPUVertexBufferDescription layout{0, sizeof(Vertex), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
        constexpr std::array attributes{
            SDL_GPUVertexAttribute{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(Vertex, x)},
            SDL_GPUVertexAttribute{1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(Vertex, color)},
        };

        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_input_state = {&layout, 1, std::data(attributes), std::size(attributes)};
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

    class TriangleRenderer
    {
    public:
        explicit TriangleRenderer(Pipeline pipeline) noexcept : pipeline_{std::move(pipeline)}
        {
        }

        auto setFrame(Color clearColor, DrawList& pending) noexcept -> void
        {
            clearColor_ = clearColor;
            std::swap(frame_, pending);
            pending.clear();
            needsUpload_ = !std::empty(frame_.triangles());
        }

        [[nodiscard]] auto present(SDL_GPUDevice* device, SDL_Window* window, Size size) -> std::expected<void, Error>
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
            const bool drawable = target.texture && size.width > 0 && size.height > 0;

            if (drawable)
            {
                if (needsUpload_)
                {
                    auto uploaded = vertices_.upload(device, commands.get(), frame_.triangles());

                    if (!uploaded)
                    {
                        return uploaded;
                    }
                }

                target.clear_color = {clearColor_.r, clearColor_.g, clearColor_.b, clearColor_.a};
                target.load_op = SDL_GPU_LOADOP_CLEAR;
                target.store_op = SDL_GPU_STOREOP_STORE;
                const RenderPass pass{SDL_BeginGPURenderPass(commands.get(), &target, 1, nullptr), SDL_EndGPURenderPass};

                if (!pass)
                {
                    return sdlError(ErrorCode::PresentationFailed, "SDL_BeginGPURenderPass");
                }

                if (!std::empty(frame_.triangles()))
                {
                    drawBatch(commands.get(), pass.get(), size);
                }
            }

            if (!SDL_SubmitGPUCommandBuffer(commands.release()))
            {
                return sdlError(ErrorCode::PresentationFailed, "SDL_SubmitGPUCommandBuffer");
            }

            // Resize redraws reuse the uploaded geometry. A minimized window may have skipped the upload.
            if (drawable)
            {
                needsUpload_ = false;
            }

            return {};
        }

    private:
        auto drawBatch(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* pass, Size size) const noexcept -> void
        {
            const std::array transform{2.0f / static_cast<float>(size.width), -2.0f / static_cast<float>(size.height), -1.0f, 1.0f};
            const auto vertexCount = static_cast<Uint32>(std::size(frame_.triangles()) * std::tuple_size_v<Triangle>);
            SDL_BindGPUGraphicsPipeline(pass, pipeline_.get());
            vertices_.bind(pass);
            SDL_PushGPUVertexUniformData(commands, 0, std::data(transform), sizeof(transform));
            SDL_DrawGPUPrimitives(pass, vertexCount, 1, 0, 0);
        }

        Pipeline pipeline_;
        VertexBuffer vertices_;
        Color clearColor_{};
        DrawList frame_;
        bool needsUpload_{};
    };
}
