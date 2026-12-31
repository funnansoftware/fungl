module;

#include <SDL3/SDL.h>
#include <cstddef>
#ifdef __EMSCRIPTEN__
#include "pathWgsl.h"
#include "triangleWgsl.h"
#elifdef __APPLE__
#include "fragmentMsl.h"
#include "hardMsl.h"
#include "hardVertexMsl.h"
#include "maskMsl.h"
#include "pathMsl.h"
#include "premultipliedMsl.h"
#include "smoothMsl.h"
#include "smoothVertexMsl.h"
#include "texturedMsl.h"
#include "vertexMsl.h"
#else
#include "fragmentSpirv.h"
#include "hardSpirv.h"
#include "hardVertexSpirv.h"
#include "maskSpirv.h"
#include "pathSpirv.h"
#include "premultipliedSpirv.h"
#include "smoothSpirv.h"
#include "smoothVertexSpirv.h"
#include "texturedSpirv.h"
#include "vertexSpirv.h"
#ifdef FUNGL_HAS_DXIL
#include "fragmentDxil.h"
#include "hardDxil.h"
#include "hardVertexDxil.h"
#include "maskDxil.h"
#include "pathDxil.h"
#include "premultipliedDxil.h"
#include "smoothDxil.h"
#include "smoothVertexDxil.h"
#include "texturedDxil.h"
#include "vertexDxil.h"
#endif
#endif

module fungl:renderer;
import std;
import :blend_mode;
import :clip_rect;
import :clip_run;
import :draw_list;
import :error;
import :path_bindings;
import :frame;
import :render_state;
import :render_snapshot;
import :gpu_deleter;
import :graphics;
#ifdef FUNGL_PAGE_CULLING
import :page_culling;
#endif
import :sdl_deleter;
import :shader_binding;
import :shader_program;
import :sdl_error;
import :texture_bindings;
import :texture_resource;
import :material_run;
import :texture_upload;
import :vertex_buffer;
import :view_mapping;
import :view_schedule;
import :window_frames;

namespace fungl::detail
{
    using GPUShader = std::unique_ptr<SDL_GPUShader, GPUDeleter<SDL_GPUShader, SDL_ReleaseGPUShader>>;
    using CommandBuffer = std::unique_ptr<SDL_GPUCommandBuffer, decltype(&SDL_CancelGPUCommandBuffer)>;
    using RenderPass = std::unique_ptr<SDL_GPURenderPass, SDLDeleter<SDL_EndGPURenderPass>>;

#ifdef __EMSCRIPTEN__
    constexpr auto ShaderFormats = SDL_GPU_SHADERFORMAT_WGSL;
#elifdef __APPLE__
    constexpr auto ShaderFormats = SDL_GPU_SHADERFORMAT_MSL;
#elifdef FUNGL_HAS_DXIL
    constexpr auto ShaderFormats = SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXIL;
#else
    constexpr auto ShaderFormats = SDL_GPU_SHADERFORMAT_SPIRV;
#endif

    namespace
    {
        enum class ShaderEntry : std::uint8_t
        {
            Vertex,
            Fill,
            Textured,
            Mask,
            Premultiplied,
            SmoothVertex,
            HardVertex,
            Smooth,
            Hard,
            Path
        };

        [[nodiscard]] auto UsesDxil(SDL_GPUDevice* device) noexcept -> bool
        {
            constexpr auto formats = SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXIL;
            return (SDL_GetGPUShaderFormats(device) & formats) == SDL_GPU_SHADERFORMAT_DXIL;
        }

        [[nodiscard]] auto CreateShader(SDL_GPUDevice* device, ShaderEntry entry) -> std::expected<GPUShader, Error>
        {
            // Each table follows the order of ShaderEntry.
            const auto index = std::to_underlying(entry);
            constexpr std::array names{"vertexMain",       "fragmentMain",   "texturedMain", "maskMain", "premultipliedMain",
                                       "smoothVertexMain", "hardVertexMain", "smoothMain",   "hardMain", "pathMain"};
            using Bytecode = std::span<const Uint8>;
            SDL_GPUShaderCreateInfo info{};
#ifdef __EMSCRIPTEN__
            const auto code = entry == ShaderEntry::Path ? Bytecode{pathWgsl} : Bytecode{triangleWgsl};
            info.format = ShaderFormats;
#elifdef __APPLE__
            const std::array msl{Bytecode{vertexMsl},        Bytecode{fragmentMsl},     Bytecode{texturedMsl},   Bytecode{maskMsl},
                                 Bytecode{premultipliedMsl}, Bytecode{smoothVertexMsl}, Bytecode{hardVertexMsl}, Bytecode{smoothMsl},
                                 Bytecode{hardMsl},          Bytecode{pathMsl}};
            const auto code = msl[index];
            info.format = ShaderFormats;
#else
            const std::array spirv{Bytecode{vertexSpirv},        Bytecode{fragmentSpirv},     Bytecode{texturedSpirv},   Bytecode{maskSpirv},
                                   Bytecode{premultipliedSpirv}, Bytecode{smoothVertexSpirv}, Bytecode{hardVertexSpirv}, Bytecode{smoothSpirv},
                                   Bytecode{hardSpirv},          Bytecode{pathSpirv}};
            auto code = spirv[index];
            info.format = SDL_GPU_SHADERFORMAT_SPIRV;
#ifdef FUNGL_HAS_DXIL

            if (UsesDxil(device))
            {
                const std::array dxil{Bytecode{vertexDxil},        Bytecode{fragmentDxil},     Bytecode{texturedDxil},   Bytecode{maskDxil},
                                      Bytecode{premultipliedDxil}, Bytecode{smoothVertexDxil}, Bytecode{hardVertexDxil}, Bytecode{smoothDxil},
                                      Bytecode{hardDxil},          Bytecode{pathDxil}};
                code = dxil[index];
                info.format = SDL_GPU_SHADERFORMAT_DXIL;
            }

#endif
#endif
            const bool vertex = entry == ShaderEntry::Vertex || entry == ShaderEntry::SmoothVertex || entry == ShaderEntry::HardVertex;
            info.code = std::data(code);
            info.code_size = std::size(code);
            info.entrypoint = names[index];
            info.stage = vertex ? SDL_GPU_SHADERSTAGE_VERTEX : SDL_GPU_SHADERSTAGE_FRAGMENT;
            info.num_uniform_buffers = vertex || (entry == ShaderEntry::Path && info.format == SDL_GPU_SHADERFORMAT_DXIL) ? 1 : 0;
            info.num_storage_buffers = entry == ShaderEntry::Path ? 1 : 0;
            info.num_samplers = entry == ShaderEntry::Textured || entry == ShaderEntry::Mask || entry == ShaderEntry::Premultiplied ? 1 : 0;

            GPUShader shader{SDL_CreateGPUShader(device, &info), {device}};

            if (!shader)
            {
                return SDLError(ErrorCode::ShaderCreationFailed, "SDL_CreateGPUShader");
            }

            return shader;
        }

        [[nodiscard]] auto BlendState(BlendMode mode, SDL_GPUBlendFactor source) noexcept -> SDL_GPUColorTargetBlendState
        {
            SDL_GPUColorTargetBlendState state{};
            state.enable_blend = true;
            state.color_blend_op = SDL_GPU_BLENDOP_ADD;
            state.src_color_blendfactor = source;
            state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

            if (mode == BlendMode::Additive)
            {
                // Keep the destination alpha.
                state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
                state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
                state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            }
            else
            {
                state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
                state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
                state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
            }

            return state;
        }

        [[nodiscard]] auto VertexInput(bool analytic) noexcept -> SDL_GPUVertexInputState
        {
            // The public vertex format stays the same for all shapes. The analytic
            // pipeline advances once per quad and reads its first triangle as a basis.
            constexpr auto floatsPerVertex = 8;
            static_assert(std::is_standard_layout_v<Vertex> && sizeof(Vertex) == floatsPerVertex * sizeof(float));
            static constexpr SDL_GPUVertexBufferDescription vertices{
                .slot = 0, .pitch = sizeof(Vertex), .input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX, .instance_step_rate = 0};
            static constexpr SDL_GPUVertexBufferDescription quads{
                .slot = 0, .pitch = 2 * sizeof(Triangle), .input_rate = SDL_GPU_VERTEXINPUTRATE_INSTANCE, .instance_step_rate = 0};
            constexpr auto xy = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
            constexpr auto rgba = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
            // In ABC, ACD, D holds both Bézier handles. The spare channels
            // of C and D preserve the local gradient frame through transforms.
            constexpr auto lastVertex = (2 * sizeof(Triangle)) - sizeof(Vertex);
            static constexpr std::array vertex{
                SDL_GPUVertexAttribute{.location = 0, .buffer_slot = 0, .format = xy, .offset = offsetof(Vertex, x)},
                SDL_GPUVertexAttribute{.location = 1, .buffer_slot = 0, .format = rgba, .offset = offsetof(Vertex, color)},
                SDL_GPUVertexAttribute{.location = 2, .buffer_slot = 0, .format = xy, .offset = offsetof(Vertex, texCoord)},
            };
            static constexpr std::array quad{
                vertex.front(),
                SDL_GPUVertexAttribute{.location = 1, .buffer_slot = 0, .format = xy, .offset = sizeof(Vertex) + offsetof(Vertex, x)},
                SDL_GPUVertexAttribute{.location = 2, .buffer_slot = 0, .format = xy, .offset = (2 * sizeof(Vertex)) + offsetof(Vertex, x)},
                SDL_GPUVertexAttribute{.location = 3, .buffer_slot = 0, .format = rgba, .offset = offsetof(Vertex, color)},
                SDL_GPUVertexAttribute{.location = 4, .buffer_slot = 0, .format = xy, .offset = offsetof(Vertex, texCoord)},
                SDL_GPUVertexAttribute{.location = 5, .buffer_slot = 0, .format = xy, .offset = sizeof(Vertex) + offsetof(Vertex, texCoord)},
                SDL_GPUVertexAttribute{.location = 6, .buffer_slot = 0, .format = rgba, .offset = sizeof(Vertex) + offsetof(Vertex, color)},
                SDL_GPUVertexAttribute{.location = 7, .buffer_slot = 0, .format = xy, .offset = (2 * sizeof(Vertex)) + offsetof(Vertex, texCoord)},
                SDL_GPUVertexAttribute{.location = 8, .buffer_slot = 0, .format = rgba, .offset = (2 * sizeof(Vertex)) + offsetof(Vertex, color)},
                SDL_GPUVertexAttribute{.location = 9, .buffer_slot = 0, .format = rgba, .offset = lastVertex + offsetof(Vertex, color)},
                SDL_GPUVertexAttribute{.location = 10, .buffer_slot = 0, .format = xy, .offset = lastVertex + offsetof(Vertex, texCoord)},
            };

            return {.vertex_buffer_descriptions = analytic ? &quads : &vertices,
                    .num_vertex_buffers = 1,
                    .vertex_attributes = analytic ? std::data(quad) : std::data(vertex),
                    .num_vertex_attributes = static_cast<Uint32>(analytic ? std::size(quad) : std::size(vertex))};
        }

        [[nodiscard]] auto CreatePipelines(SDL_GPUDevice* device, ShaderTarget target, const GPUShader& fragment, SDL_GPUBlendFactor source,
                                           ShaderEntry vertexEntry = ShaderEntry::Vertex) -> std::expected<BlendPipelines, Error>
        {
            auto vertex = CreateShader(device, vertexEntry);

            if (!vertex)
            {
                return std::unexpected{std::move(vertex.error())};
            }

            SDL_GPUColorTargetDescription colorTarget{};
            colorTarget.format = target.format;

            SDL_GPUGraphicsPipelineCreateInfo info{};
            info.vertex_input_state = VertexInput(vertexEntry != ShaderEntry::Vertex);
            info.vertex_shader = vertex->get();
            info.fragment_shader = fragment.get();
            info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
            info.multisample_state.sample_count = target.samples;
            info.target_info.color_target_descriptions = &colorTarget;
            info.target_info.num_color_targets = 1;

            BlendPipelines pipelines;

            // Draws choose a mode after geometry is retained, so create every mode now.
            for (const auto mode : {BlendMode::Alpha, BlendMode::Additive})
            {
                colorTarget.blend_state = BlendState(mode, source);
                Pipeline pipeline{SDL_CreateGPUGraphicsPipeline(device, &info), {device}};

                if (!pipeline)
                {
                    return SDLError(ErrorCode::PipelineCreationFailed, "SDL_CreateGPUGraphicsPipeline");
                }

                pipelines[std::to_underlying(mode)] = std::move(pipeline);
            }

            return pipelines;
        }

        struct Stages
        {
            ShaderEntry fragment{ShaderEntry::Fill};
            ShaderEntry vertex{ShaderEntry::Vertex};
        };

        [[nodiscard]] auto CreatePipelines(SDL_GPUDevice* device, ShaderTarget format, Stages stages) -> std::expected<BlendPipelines, Error>
        {
            auto fragment = CreateShader(device, stages.fragment);

            if (!fragment)
            {
                return std::unexpected{std::move(fragment.error())};
            }

            // Render textures already include source alpha in their RGB channels.
            const auto source = stages.fragment == ShaderEntry::Premultiplied ? SDL_GPU_BLENDFACTOR_ONE : SDL_GPU_BLENDFACTOR_SRC_ALPHA;
            return CreatePipelines(device, format, *fragment, source, stages.vertex);
        }

        [[nodiscard]] auto InputFor(const MaterialRun* run) noexcept -> ShaderInput
        {
            if (run == nullptr)
            {
                return ShaderInput::Fill;
            }

            return std::holds_alternative<std::shared_ptr<const TextMask>>(run->source) ? ShaderInput::Text : ShaderInput::Sprite;
        }
    }

    [[nodiscard]] extern auto CreateFragmentPipelines(SDL_GPUDevice* device, ShaderTarget format, const SDL_GPUShaderCreateInfo& info)
        -> std::expected<BlendPipelines, Error>
    {
        const GPUShader fragment{SDL_CreateGPUShader(device, &info), {device}};

        if (!fragment)
        {
            return SDLError(ErrorCode::ShaderCreationFailed, "SDL_CreateGPUShader");
        }

        return CreatePipelines(device, format, fragment, SDL_GPU_BLENDFACTOR_SRC_ALPHA);
    }

    [[nodiscard]] extern auto CreateFillPipelines(SDL_GPUDevice* device, ShaderTarget format) -> std::expected<BlendPipelines, Error>
    {
        return CreatePipelines(device, format, {.fragment = ShaderEntry::Fill});
    }

    // Each render target owns its pipelines, frame and upload caches.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    class TriangleRenderer
    {
    public:
        TriangleRenderer(ShaderTarget target, BlendPipelines fill, GPUTexture multisample) : target_{target}, multisample_{std::move(multisample)}
        {
            StorePipelines(pipelines_, ShaderInput::Fill, std::move(fill));
        }

        [[nodiscard]] auto format() const noexcept -> SDL_GPUTextureFormat
        {
            return target_.format;
        }

        [[nodiscard]] auto shaderTarget() const noexcept -> ShaderTarget
        {
            return target_;
        }

        auto setFrame(Color clearColor, Frame& pending) noexcept -> void
        {
            clearColor_ = clearColor;
            std::swap(frame_, pending);
            pending.clear();

            // A buffer survives while any layer still draws its layout. Release old masks before pruning bindings.
            for (auto&& [position, buffer] : std::views::zip(std::views::iota(0UZ), retained_))
            {
                if (!buffer.layout)
                {
                    buffer.layout = buffer.drawn.lock();
                }

                if (!buffer.layout || !isDrawn(buffer.layout, position))
                {
                    buffer.release();
                }
            }

            // Keep live buffers in order and move unused ones to the end.
            // setFrame must not allocate temporary partition storage.
            if (std::size(retained_) > frame_.layerCount)
            {
                auto next = 0UZ;

                for (auto&& [index, buffer] : std::views::zip(std::views::iota(0UZ), retained_))
                {
                    if (buffer.layout)
                    {
                        if (index != next)
                        {
                            std::swap(retained_[next], buffer);
                        }

                        ++next;
                    }
                }
            }

            while (std::size(retained_) > frame_.layerCount)
            {
                retained_.pop_back();
            }

            while (std::size(segments_) > frame_.layerCount)
            {
                segments_.pop_back();
            }

            textures_.discardUnused();
            paths_.discardUnused();
            needsUpload_ = !frame_.empty();
        }

        // True when the frame was drawn to a swapchain texture.
        [[nodiscard]] auto present(SDL_GPUDevice* device, SDL_Window* window, Size size, std::optional<Size> logicalSize,
                                   std::optional<WindowFrames>& screenshots) -> std::expected<bool, Error>
        {
            CommandBuffer commands{SDL_AcquireGPUCommandBuffer(device), SDL_CancelGPUCommandBuffer};

            if (!commands)
            {
                return SDLError(ErrorCode::PresentationFailed, "SDL_AcquireGPUCommandBuffer");
            }

            SDL_GPUColorTargetInfo target{};
            Uint32 width{};
            Uint32 height{};

            if (!SDL_WaitAndAcquireGPUSwapchainTexture(commands.get(), window, &target.texture, &width, &height))
            {
                return SDLError(ErrorCode::PresentationFailed, "SDL_WaitAndAcquireGPUSwapchainTexture");
            }

            // After acquisition SDL requires submission even if recording fails.
            commands.get_deleter() = SDL_SubmitGPUCommandBuffer;
            const bool drawable = target.texture != nullptr && size.width > 0 && size.height > 0 && width > 0 && height > 0;
            const Size pixels{.width = static_cast<int>(width), .height = static_cast<int>(height)};

            if (drawable && screenshots)
            {
                auto frame = screenshots->acquire(device, format(), pixels);

                if (!frame)
                {
                    return std::unexpected{std::move(frame.error())};
                }

                // The blit pushes its own fragment uniforms. Keep the full WebGPU budget for the scene.
                if (auto result = submitToTexture(device, frame->get(), size, pixels, logicalSize); !result)
                {
                    return std::unexpected{std::move(result.error())};
                }

                return screenshots->present(commands.release(), target.texture, std::move(*frame), pixels);
            }

            return submitFrame(device, std::move(commands), drawable ? &target : nullptr, size, pixels, logicalSize)
                .transform([drawable] { return drawable; });
        }

        [[nodiscard]] auto renderToTexture(SDL_GPUDevice* device, SDL_GPUTexture* texture, Size size) -> std::expected<void, Error>
        {
            auto result = submitToTexture(device, texture, size, size, std::nullopt);

            if (result)
            {
                // Only a window redraws its last frame. Release the textures that this one used.
                frame_.clear();

                for (auto& buffer : retained_)
                {
                    buffer.drawn = std::exchange(buffer.layout, {});
                }
            }

            return result;
        }

    private:
        friend struct WindowTestAccess;

        [[nodiscard]] auto submitToTexture(SDL_GPUDevice* device, SDL_GPUTexture* texture, Size size, Size pixels, std::optional<Size> logicalSize)
            -> std::expected<void, Error>
        {
            // Keep any recorded uploads in sync with the cache even if a later allocation throws.
            CommandBuffer commands{SDL_AcquireGPUCommandBuffer(device), SDL_SubmitGPUCommandBuffer};

            if (!commands)
            {
                return SDLError(ErrorCode::PresentationFailed, "SDL_AcquireGPUCommandBuffer");
            }

            SDL_GPUColorTargetInfo target{};
            target.texture = multisample_ ? multisample_.get() : texture;
            target.resolve_texture = multisample_ ? texture : nullptr;
            // Without cycling, SDL waits for earlier passes that still sample this texture.
            return submitFrame(device, std::move(commands), &target, size, pixels, logicalSize);
        }

        [[nodiscard]] auto submitFrame(SDL_GPUDevice* device, CommandBuffer commands, SDL_GPUColorTargetInfo* target, Size size, Size pixels,
                                       std::optional<Size> logicalSize) -> std::expected<void, Error>
        {
            auto recorded =
                target != nullptr ? recordFrame(device, commands.get(), *target, size, pixels, logicalSize) : std::expected<void, Error>{};

            if (!SDL_SubmitGPUCommandBuffer(commands.release()))
            {
                auto error = SDLError(ErrorCode::PresentationFailed, "SDL_SubmitGPUCommandBuffer");

                // Failed uploads leave the buffer contents uncertain. A redraw only reads them.
                if (needsUpload_)
                {
                    textures_ = {};
                    paths_.clear();
                    clearBuffers();
                }

                return error;
            }

            if (!recorded && needsUpload_)
            {
                // Commands submitted after a recording failure can include some of the patches.
                clearBuffers();
            }
            else if (target != nullptr && needsUpload_)
            {
                // A successful upload leaves only the layout and revision needed for redraw.
                // A minimized window keeps its pending snapshots until it can upload them.
                for (auto& layer : frame_.submitted())
                {
                    if (layer.retained)
                    {
                        retained_[layer.vertexSource].revision = layer.retained->revision;
                        layer.retained.reset();
                    }
                }

                needsUpload_ = false;
            }

            return recorded;
        }

        [[nodiscard]] auto recordFrame(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, SDL_GPUColorTargetInfo& target, Size size, Size pixels,
                                       std::optional<Size> logicalSize) -> std::expected<void, Error>
        {
#ifdef FUNGL_RENDER_STATS
            stats_ = {};
#endif

            if (needsUpload_)
            {
                if (auto uploaded = uploadFrame(device, commands); !uploaded)
                {
                    return uploaded;
                }
            }

            target.clear_color = {.r = clearColor_.r, .g = clearColor_.g, .b = clearColor_.b, .a = clearColor_.a};
            target.load_op = SDL_GPU_LOADOP_CLEAR;
            target.store_op = target.resolve_texture != nullptr ? SDL_GPU_STOREOP_RESOLVE : SDL_GPU_STOREOP_STORE;
            const RenderPass pass{SDL_BeginGPURenderPass(commands, &target, 1, nullptr)};

            if (!pass)
            {
                return SDLError(ErrorCode::PresentationFailed, "SDL_BeginGPURenderPass");
            }

#ifdef FUNGL_RENDER_STATS
            ++stats_.passes;
#endif

            PassState state{commands, pass.get(), size, logicalSize, pixels};

            for (auto&& [layer, segment] : std::views::zip(frame_.submitted(), segments_))
            {
                drawImmediate(state, segment, layer.before);
                const auto& buffer = retained_[layer.vertexSource];

                if (!buffer.layout || buffer.layout->count == 0)
                {
                    continue;
                }

                if (frame_.ordered(layer))
                {
                    state.buffer = &buffer.vertices;

                    for (const auto& draw : layer.views->draws)
                    {
                        const auto& view = layer.views->ranges[draw.view];
                        const auto* material = draw.material == std::dynamic_extent ? nullptr : &buffer.layout->materials[draw.material];
                        state.transform = view.transform;
                        drawRange(state, view.clip, ShaderAccess::get(view.shader), view.blend, material, draw.first, draw.end, view.edges);
                    }

                    continue;
                }

                std::span<const ViewSchedule::Range> views;

                if (layer.views)
                {
                    views = layer.views->ranges;
                }
                else
                {
                    state.transform = layer.transform;
#ifdef FUNGL_PAGE_CULLING
                    if (drawVisiblePages(state, layer))
                    {
                        continue;
                    }
#endif
                }

                drawBatch(state, buffer.vertices, buffer.layout->count, buffer.layout->materials, {}, layer.clip, views);
            }

            drawImmediate(state, vertices_, frame_.immediate);
            return {};
        }

        // The scissor, transform, pipeline and fragment bindings live for the
        // entire pass, independently of which layer owns the vertex buffer.
        struct PassState
        {
            SDL_GPUCommandBuffer* commands;
            SDL_GPURenderPass* pass;
            Size size;
            RootMapping root;
            Size pixels;
            std::optional<Transform2D> fit;
            std::array<int, 4> current;
            std::optional<ClipRect> previousClip;
            bool initialized{};
            bool visible{true};
            bool shaderMask{};
            Transform2D transform;
            Frame::ViewBinding view;
            Frame::FragmentBinding fragment;
            SDL_GPUGraphicsPipeline* pipeline{};
            const MaterialRun* texture{};
            const PathRecords* path{};
            const VertexBuffer* buffer{};
            const VertexBuffer* bound{};
            std::size_t offset{};

            auto bind(std::size_t first) noexcept -> void
            {
                if (bound != buffer || offset != first)
                {
                    buffer->bind(pass, first);
                    bound = buffer;
                    offset = first;
                }
            }

            PassState(SDL_GPUCommandBuffer* commandBuffer, SDL_GPURenderPass* renderPass, Size targetSize, std::optional<Size> logicalSize,
                      Size pixelSize) noexcept
                : commands{commandBuffer},
                  pass{renderPass},
                  size{targetSize},
                  root{targetSize, logicalSize},
                  pixels{pixelSize},
                  current{0, 0, pixels.width, pixels.height}
            {
                if (logicalSize)
                {
                    fit = root.transform();
                }
            }

            [[nodiscard]] auto selectClip(const std::optional<ClipRect>& clip) noexcept -> bool
            {
                if (initialized && previousClip == clip)
                {
                    return visible;
                }

                initialized = true;
                previousClip = clip;
                const auto next = root.scissor(clip, pixels);
                const auto [x, y, width, height] = next;
                visible = width > 0 && height > 0;

                if (!visible)
                {
                    return false;
                }

                if (current != next)
                {
                    const SDL_Rect rect{.x = x, .y = y, .w = width, .h = height};
                    SDL_SetGPUScissor(pass, &rect);
                    current = next;
                }

                return true;
            }
        };

        auto applyView(PassState& state, const std::optional<ClipRect>& clip) noexcept -> void
        {
            if (state.view.change(state.transform, clip))
            {
                const auto t = state.fit ? *state.fit * state.transform : state.transform;
                // Reach every sample of a partially covered pixel. Otherwise
                // MSAA would attenuate coverage a second time during resolve.
                constexpr float rasterMargin = 0.01F;
                const float padding = (target_.samples == SDL_GPU_SAMPLECOUNT_1 ? 0.5F : 1.0F) + rasterMargin;
                const auto width = static_cast<float>(state.size.width);
                const auto height = static_cast<float>(state.size.height);
                std::array<float, 4> circle{};
                state.shaderMask = false;

                if (state.view.mask != nullptr)
                {
                    const auto [x, y, rx, ry] = state.root.maskPixels(*state.view.mask, state.pixels);
                    // Fall back to double-precision chords if a float loses the
                    // pixel center or the squared radius would underflow.
                    constexpr double limit = 1.0 / std::numeric_limits<float>::epsilon();

                    if (std::abs(x) < limit && std::abs(y) < limit && rx < limit && ry < limit && rx * rx >= std::numeric_limits<float>::min())
                    {
                        circle = {static_cast<float>(x), static_cast<float>(y), static_cast<float>(rx), static_cast<float>(rx / ry)};
                        state.shaderMask = true;
                    }
                }

                const std::array transform{2.0F / width,
                                           -2.0F / height,
                                           static_cast<float>(state.pixels.width) / width,
                                           static_cast<float>(state.pixels.height) / height,
                                           t.xx,
                                           t.xy,
                                           t.yx,
                                           t.yy,
                                           t.tx,
                                           t.ty,
                                           padding,
                                           0.0F,
                                           circle[0],
                                           circle[1],
                                           circle[2],
                                           circle[3]};
                SDL_PushGPUVertexUniformData(state.commands, 0, std::data(transform), static_cast<Uint32>(std::span{transform}.size_bytes()));
#ifdef FUNGL_RENDER_STATS
                ++stats_.vertexPushes;
#endif
            }
        }

        // Custom shaders have no mask input. For them and additional ancestor
        // circles, intersect horizontal chords at pixel centers and coalesce
        // identical rows. Disjoint scissors preserve blending and draw order.
        static auto drawMasked(PassState& state, const ClipRect::Mask* mask, const auto& draw) noexcept -> void
        {
            const auto [x, y, width, height] = state.current;
            constexpr double pixelCenter = 0.5;
            SDL_Rect band{};
            const auto flush = [&]
            {
                if (band.w > 0)
                {
                    SDL_SetGPUScissor(state.pass, &band);
                    draw();
                }
            };

            for (int row = y; row < y + height; ++row)
            {
                int left = x;
                int right = x + width;

                for (const auto* circle = mask; circle != nullptr && left < right; circle = circle->parent.get())
                {
                    const auto [cx, cy, rx, ry] = state.root.maskPixels(*circle, state.pixels);
                    const auto dy = std::abs(row + pixelCenter - cy);

                    if (dy > ry)
                    {
                        right = left;
                        break;
                    }

                    const auto half = std::sqrt((ry - dy) * (ry + dy)) * (rx / ry);
                    left = static_cast<int>(std::clamp<double>(std::ceil(cx - half - pixelCenter), left, right));
                    right = static_cast<int>(std::clamp<double>(std::floor(cx + half - pixelCenter) + 1, left, right));
                }

                if (band.x == left && band.w == right - left)
                {
                    ++band.h;
                }
                else
                {
                    flush();
                    band = {.x = left, .y = row, .w = right - left, .h = 1};
                }
            }

            flush();
            const SDL_Rect restore{.x = x, .y = y, .w = width, .h = height};
            SDL_SetGPUScissor(state.pass, &restore);
        }

        auto drawRange(PassState& state, const std::optional<ClipRect>& clip, const BoundShader* shader, BlendMode blend, const MaterialRun* material,
                       std::size_t first, std::size_t end, EdgeMode edges = EdgeMode::Hard) noexcept -> void
        {
            if (!state.selectClip(clip))
            {
                return;
            }

            applyView(state, clip);

            if (shader != nullptr && state.fragment.change(*shader))
            {
                const auto bytes = state.fragment.current;
                SDL_PushGPUFragmentUniformData(state.commands, 0, std::data(bytes), static_cast<Uint32>(std::size(bytes)));
#ifdef FUNGL_RENDER_STATS
                ++stats_.fragmentPushes;
#endif
            }

            const auto* shape = material != nullptr ? material->analytic() : nullptr;
            const auto* texture = shape != nullptr ? nullptr : material;
            const auto& pipelines = shader != nullptr ? shader->program->pipelines : pipelines_;
            const auto mode = std::to_underlying(blend);
            auto* pipeline = shader == nullptr && IsPremultiplied(texture) ? premultiplied_[mode].get()
                                                                           : pipelines[mode][std::to_underlying(InputFor(texture))].get();

            if (shape != nullptr)
            {
                const auto& analytic = shape->path ? pathPipelines_ : shapePipelines_;
                pipeline = shape->edges.value_or(edges) == EdgeMode::Smooth ? analytic.smooth[mode].get() : analytic.hard[mode].get();
            }

            if (state.pipeline != pipeline)
            {
                state.pipeline = pipeline;
                state.texture = nullptr;
                state.path = nullptr;
                SDL_BindGPUGraphicsPipeline(state.pass, pipeline);
#ifdef FUNGL_RENDER_STATS
                ++stats_.pipelineBinds;
#endif
            }

            if (shape != nullptr && shape->path && state.path != shape->path.get())
            {
                if (const auto offset = paths_.bind(state.pass, shape->path))
                {
                    const std::array<Uint32, 4> location{*offset};
                    SDL_PushGPUFragmentUniformData(state.commands, 0, std::data(location), static_cast<Uint32>(std::span{location}.size_bytes()));
                    // A later custom shader must restore its parameters in slot zero.
                    state.fragment = {};
#ifdef FUNGL_RENDER_STATS
                    ++stats_.fragmentPushes;
#endif
                }

                state.path = shape->path.get();
            }

            if (texture != nullptr && (state.texture == nullptr || !state.texture->sameSource(*texture)))
            {
                textures_.bind(state.pass, *texture);
                state.texture = texture;
#ifdef FUNGL_RENDER_STATS
                ++stats_.textureBinds;
#endif
            }

            drawPrimitives(state, shape != nullptr, shader == nullptr, first, end);
        }

        auto drawPrimitives(PassState& state, bool instanced, bool builtin, std::size_t first, std::size_t end) noexcept -> void
        {
            constexpr Uint32 verticesPerTriangle = std::tuple_size_v<Triangle>;
            // An odd number of preceding triangles is not an integral instance
            // offset. Rebase the buffer so vertex IDs always start at zero.
            state.bind(instanced ? first : 0);

            const auto draw = [&]
            {
                if (instanced)
                {
                    SDL_DrawGPUPrimitives(state.pass, 2 * verticesPerTriangle, static_cast<Uint32>((end - first) / 2), 0, 0);
                }
                else
                {
                    const auto offset = static_cast<Uint32>(first * verticesPerTriangle);
                    const auto count = static_cast<Uint32>((end - first) * verticesPerTriangle);
                    SDL_DrawGPUPrimitives(state.pass, count, 1, offset, 0);
                }
#ifdef FUNGL_RENDER_STATS
                ++stats_.draws;
#endif
            };

            const auto* mask = state.view.mask;

            if (state.shaderMask && builtin)
            {
                mask = mask->parent.get();
            }

            if (mask != nullptr)
            {
                drawMasked(state, mask, draw);
            }
            else
            {
                draw();
            }
        }

#ifdef FUNGL_PAGE_CULLING
        [[nodiscard]] auto drawVisiblePages(PassState& state, const Frame::Layer& layer) noexcept -> bool
        {
            const auto& buffer = retained_[layer.vertexSource];

            if (!layer.clip || state.fit || state.size != state.pixels || !buffer.culling.supports(layer.transform, state.size))
            {
                return false;
            }

            if (state.selectClip(layer.clip))
            {
                state.buffer = &buffer.vertices;
                buffer.culling.draw(layer.transform, state.current, buffer.layout->count, [&](std::size_t first, std::size_t end)
                                    { drawRange(state, layer.clip, nullptr, BlendMode::Alpha, nullptr, first, end); });
            }

            return true;
        }
#endif

        auto drawImmediate(PassState& state, const VertexBuffer& buffer, const DrawList& list) noexcept -> void
        {
            // Empty segments leave the previous transform in place.
            if (!std::empty(SubmittedTriangles(list)))
            {
                state.transform = SubmittedTransform(list);
                drawBatch(state, buffer, std::size(SubmittedTriangles(list)), MaterialRuns(list), ClipRuns(list), {}, {});
            }
        }

        [[nodiscard]] auto isDrawn(const std::shared_ptr<const RenderSnapshot::Layout>& layout, std::size_t position) const noexcept -> bool
        {
            const auto layers = frame_.submitted();
            const auto matches = [&layout](const Frame::Layer& layer) { return layer.retained && layer.retained->layout == layout; };

            // Layers rarely move, so check the current position before searching.
            return (position < std::size(layers) && matches(layers[position])) || std::ranges::any_of(layers, matches);
        }

        // A queued snapshot is immutable. Editing the list between draws creates
        // a different snapshot even when the layout stays the same.
        auto selectVertexSources() -> void
        {
            const auto layers = frame_.submitted();

            // The common one- and two-view cases need no scratch storage.
            if (std::size(layers) <= 2)
            {
                for (auto&& [index, layer] : std::views::zip(std::views::iota(0UZ), layers))
                {
                    layer.vertexSource = layer.retained == layers.front().retained ? 0 : index;
                }

                return;
            }

            // Group matching snapshots without changing painter order or scanning
            // every preceding layer for each distinct list.
            layerOrder_.resize(std::size(layers));
            std::ranges::iota(layerOrder_, 0UZ);
            const auto snapshot = [layers](std::size_t index) { return layers[index].retained.get(); };
            std::ranges::sort(layerOrder_, {}, snapshot);
            const auto same = [&](std::size_t a, std::size_t b) { return snapshot(a) == snapshot(b); };

            for (auto group : layerOrder_ | std::views::chunk_by(same))
            {
                const auto first = std::ranges::min(group);

                for (const auto index : group)
                {
                    layers[index].vertexSource = first;
                }
            }
        }

        // Move each buffer to the first layer that draws its snapshot. Adding, removing or reordering
        // lists then leaves the vertices of the others in place.
        auto arrangeBuffers() -> void
        {
            segments_.resize(frame_.layerCount);
            retained_.resize(frame_.layerCount);
            selectVertexSources();

            for (auto&& [position, layer, buffer] : std::views::zip(std::views::iota(0UZ), frame_.submitted(), retained_))
            {
                const auto* layout = layer.retained && layer.vertexSource == position ? layer.retained->layout.get() : nullptr;

                if (buffer.layout.get() == layout)
                {
                    continue;
                }

                const auto rest = std::span{retained_}.subspan(position);
                auto match = std::ranges::find_if(rest, [layout](const RetainedBuffer& other) { return other.layout.get() == layout; });

                // A new layout takes an unused buffer before one that a later layer needs.
                if (match == std::end(rest))
                {
                    match = std::ranges::find_if(rest, [](const RetainedBuffer& other) { return !other.layout; });
                }

                if (match == std::end(rest))
                {
                    // A layout drawn more than once can leave more buffers than layers that need them.
                    buffer.release();
                }
                else
                {
                    std::swap(buffer, *match);
                }
            }
        }

        auto clearBuffers() noexcept -> void
        {
            segments_.clear();
            retained_.clear();
        }

        [[nodiscard]] auto uploadFrame(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands) -> std::expected<void, Error>
        {
            arrangeBuffers();

            for (auto&& [position, layer, segment, buffer] : std::views::zip(std::views::iota(0UZ), frame_.submitted(), segments_, retained_))
            {
                if (auto result = uploadImmediate(device, commands, segment, layer.before); !result)
                {
                    return result;
                }

                if (!layer.retained || layer.vertexSource != position || layer.retained->revision == buffer.revision)
                {
                    continue;
                }

                buffer.layout = layer.retained->layout;

                if (buffer.layout->count == 0)
                {
                    continue;
                }

                // Invalidate before recording. A later allocation can throw and the command
                // buffer will still be submitted by its deleter.
                const auto previous = std::exchange(buffer.revision, 0);

#ifdef FUNGL_PAGE_CULLING
                buffer.culling.update(*layer.retained, previous);
#endif

                if (auto result = buffer.vertices.upload(device, commands, *layer.retained, previous); !result)
                {
                    return result;
                }

#ifdef FUNGL_RENDER_STATS
                stats_.uploads += buffer.vertices.uploads();
                stats_.uploadBytes += buffer.vertices.uploadBytes();
#endif

                if (previous == 0)
                {
                    if (auto result = prepareMaterials(device, commands, buffer.layout->materials); !result)
                    {
                        return result;
                    }
                }
            }

            return uploadImmediate(device, commands, vertices_, frame_.immediate);
        }

        [[nodiscard]] auto uploadImmediate(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, VertexBuffer& buffer, const DrawList& list)
            -> std::expected<void, Error>
        {
            if (std::empty(SubmittedTriangles(list)))
            {
                return {};
            }

            if (auto result = buffer.upload(device, commands, SubmittedTriangles(list)); !result)
            {
                return result;
            }

#ifdef FUNGL_RENDER_STATS
            stats_.uploads += buffer.uploads();
            stats_.uploadBytes += buffer.uploadBytes();
#endif
            return prepareMaterials(device, commands, MaterialRuns(list));
        }

        [[nodiscard]] auto prepareAnalytic(SDL_GPUDevice* device, const MaterialRun::Analytic& shape) -> std::expected<void, Error>
        {
            auto& pipelines = shape.path ? pathPipelines_ : shapePipelines_;

            // Replaying an unchanged retained buffer with a new edge mode
            // skips upload, so prepare every variant the capture can use.
            if (!pipelines.smooth.front() && shape.edges != EdgeMode::Hard)
            {
                auto created = CreatePipelines(
                    device, target_, {.fragment = shape.path ? ShaderEntry::Path : ShaderEntry::Smooth, .vertex = ShaderEntry::SmoothVertex});

                if (!created)
                {
                    return std::unexpected{std::move(created.error())};
                }

                pipelines.smooth = std::move(*created);
            }

            if (!pipelines.hard.front() && !shape.canFill && shape.edges != EdgeMode::Smooth)
            {
                auto created = CreatePipelines(device, target_,
                                               {.fragment = shape.path ? ShaderEntry::Path : ShaderEntry::Hard, .vertex = ShaderEntry::HardVertex});

                if (!created)
                {
                    return std::unexpected{std::move(created.error())};
                }

                pipelines.hard = std::move(*created);
            }

            return {};
        }

        [[nodiscard]] auto prepareMaterials(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands, std::span<const MaterialRun> runs)
            -> std::expected<void, Error>
        {
            bool hasPaths{};

            for (const auto& run : runs)
            {
                if (const auto* shape = run.analytic())
                {
                    hasPaths = hasPaths || shape->path;

                    if (auto result = prepareAnalytic(device, *shape); !result)
                    {
                        return result;
                    }

                    continue;
                }

                const auto input = InputFor(&run);
                const bool premultiplied = IsPremultiplied(&run);

                // Every blend mode of an input is stored together.
                if (premultiplied ? premultiplied_.front() : pipelines_.front()[std::to_underlying(input)])
                {
                    continue;
                }

                const auto entry = input == ShaderInput::Text ? ShaderEntry::Mask : ShaderEntry::Textured;
                auto created = CreatePipelines(device, target_, {.fragment = premultiplied ? ShaderEntry::Premultiplied : entry});

                if (!created)
                {
                    return std::unexpected{std::move(created.error())};
                }

                if (premultiplied)
                {
                    premultiplied_ = std::move(*created);
                }
                else
                {
                    StorePipelines(pipelines_, input, std::move(*created));
                }
            }

            if (hasPaths)
            {
                if (auto result = paths_.prepare(device, commands, runs, UsesDxil(device)); !result)
                {
                    return result;
                }
            }

            auto prepared = textures_.prepare(device, commands, runs);
#ifdef FUNGL_RENDER_STATS
            stats_.textTextures += textures_.created();
#endif
            return prepared;
        }

        auto drawBatch(PassState& state, const VertexBuffer& buffer, std::size_t triangleCount, std::span<const MaterialRun> runs,
                       std::span<const ClipRun> clips, std::optional<ClipRect> layerClip, std::span<const ViewSchedule::Range> views) noexcept -> void
        {
            if (triangleCount == 0)
            {
                return;
            }

            state.buffer = &buffer;
            auto edges = EdgeMode::Hard;
            const BoundShader* layerShader{};
            auto layerBlend = BlendMode::Alpha;

            // Intersect each material with the immediate clip runs or the retained
            // scene's view ranges without splitting or uploading the vertex buffer.
            for (std::size_t first = 0; first < triangleCount;)
            {
                auto end = triangleCount;

                if (!std::empty(views) && views.front().firstTriangle == first)
                {
                    state.transform = views.front().transform;
                    layerClip = views.front().clip;
                    layerShader = ShaderAccess::get(views.front().shader);
                    layerBlend = views.front().blend;
                    edges = views.front().edges;
                    views = views.subspan(1);
                }

                if (!std::empty(views))
                {
                    end = views.front().firstTriangle;
                }

                auto clip = layerClip;
                const auto* shader = layerShader;
                auto blend = layerBlend;

                while (!std::empty(clips) && clips.front().firstTriangle + clips.front().triangleCount <= first)
                {
                    clips = clips.subspan(1);
                }

                if (!std::empty(clips))
                {
                    const auto& run = clips.front();

                    if (first < run.firstTriangle)
                    {
                        end = run.firstTriangle;
                    }
                    else
                    {
                        end = run.firstTriangle + run.triangleCount;
                        clip = run.clip;
                        shader = ShaderAccess::get(run.shader);
                        blend = run.blend;
                    }
                }

                const auto* material = NextMaterial(runs, first, end, edges);
                drawRange(state, clip, shader, blend, material, first, end, edges);
                first = end;
            }
        }

#ifdef FUNGL_RENDER_STATS
        struct Statistics
        {
            std::size_t draws{};
            std::size_t pipelineBinds{};
            std::size_t vertexPushes{};
            std::size_t fragmentPushes{};
            std::size_t passes{};
            std::size_t uploads{};
            std::size_t uploadBytes{};
            std::size_t textureBinds{};
            std::size_t textTextures{};
        } stats_;
#endif
        ShaderTarget target_;
        GPUTexture multisample_;
        // Built-in pipelines use the same ShaderInput indices as custom programs.
        PipelineTable pipelines_;
        BlendPipelines premultiplied_;

        struct AnalyticPipelines
        {
            BlendPipelines smooth;
            BlendPipelines hard;
        };

        AnalyticPipelines shapePipelines_;
        AnalyticPipelines pathPipelines_;
        PathBindings paths_;
        TextureBindings textures_;
        VertexBuffer vertices_;
        Color clearColor_{};

        // Each distinct snapshot in a frame owns one buffer on this target.
        // Views of the same snapshot bind it with their own draw state.
        struct RetainedBuffer
        {
            VertexBuffer vertices;
#ifdef FUNGL_PAGE_CULLING
            PageCulling culling;
#endif
            std::shared_ptr<const RenderSnapshot::Layout> layout;
            // A render texture recognizes an unchanged list by its layout without keeping the list's textures.
            std::weak_ptr<const RenderSnapshot::Layout> drawn;
            std::uint64_t revision{};

            // Keep the allocation for the next layout.
            auto release() noexcept -> void
            {
                layout.reset();
                drawn.reset();
                revision = 0;
            }
        };

        std::vector<RetainedBuffer> retained_;
        std::vector<std::size_t> layerOrder_;
        // Immediate segments change every frame, so their buffers stay with the layer position.
        std::vector<VertexBuffer> segments_;
        Frame frame_;
        bool needsUpload_{};
    };
}
