module;

#include <SDL3/SDL.h>

module fungl;

import std;
import :context;
import :draw_list;
import :frame;
import :image;
import :render_snapshot;
import :render_surface;
import :render_state;
import :render_target;
import :renderer;
import :resolved_state;
import :sdl_error;
import :sprite;
import :surface;
import :texture_download;
import :texture_resource;
import :material_run;
import :texture_upload;
import :view_mapping;
import :view_schedule;
import :window;

#define FUNGL_WINDOW_TEST_ACCESS_IMPLEMENTATION
#include "WindowTestAccess.h"

namespace fungl::detail
{
    struct WindowTestAccess
    {
        static auto beginCapture(const Window& window) noexcept -> void
        {
            const auto surface = window.windowSurface();
            surface->context->captureOwner = surface->id;
        }

        [[nodiscard]] static auto hasCaptureOwner(const Window& window) noexcept -> bool
        {
            return window.windowSurface()->context->captureOwner != 0;
        }

        [[nodiscard]] static auto gpuDevice(const RenderTarget& target) noexcept -> SDL_GPUDevice*
        {
            return target.surface_->context->device.get();
        }

        [[nodiscard]] static auto lastRenderStats(const RenderTarget& target) noexcept -> test::RenderStats
        {
            const auto& stats = target.surface_->renderer.stats_;
            return {.draws = stats.draws,
                    .pipelineBinds = stats.pipelineBinds,
                    .vertexPushes = stats.vertexPushes,
                    .fragmentPushes = stats.fragmentPushes,
                    .passes = stats.passes,
                    .uploads = stats.uploads,
                    .uploadBytes = stats.uploadBytes,
                    .textureBinds = stats.textureBinds,
                    .textTextures = stats.textTextures};
        }

        [[nodiscard]] static auto stagingBytes(const Window& window) noexcept -> std::array<std::size_t, 2>
        {
            return window.surface_->renderer.textures_.stagingBytes();
        }

        [[nodiscard]] static auto keepsSwapchainFormat(const Window& window) noexcept -> bool
        {
            const auto surface = window.windowSurface();
            return SDL_GetGPUSwapchainTextureFormat(surface->context->device.get(), surface->window.get()) == surface->renderer.format();
        }

        [[nodiscard]] static auto switchPresentModeForAnotherFormat(Window& window) -> std::expected<void, Error>
        {
            // No swapchain has this format, so the switch must be undone.
            return window.windowSurface()->setPresentMode(SDL_GPU_PRESENTMODE_VSYNC, SDL_GPU_TEXTUREFORMAT_INVALID);
        }

        [[nodiscard]] static auto selectFragmentOrder(Window& window, std::size_t lastOffset) noexcept -> bool
        {
            return window.surface_->pending.selectFragmentOrder(lastOffset);
        }

        [[nodiscard]] static auto lastSubmission(const Window& window) noexcept -> test::Submission
        {
            const auto layers = window.surface_->pending.submitted();

            if (std::empty(layers) || !layers.back().retained)
            {
                return {};
            }

            const auto& layer = layers.back();
            return {.geometry = layer.retained.get(),
                    .revision = layer.retained->revision,
                    .views = layer.views.get(),
                    .ranges = layer.views ? std::size(layer.views->ranges) : 0,
                    .textures = static_cast<std::size_t>(
                        std::ranges::count_if(layer.retained->layout->materials, [](const MaterialRun& run) { return run.analytic() == nullptr; }))};
        }

        [[nodiscard]] static auto observePending(Window& window) noexcept -> std::weak_ptr<const DrawList>
        {
            return window.pendingDrawList();
        }

        // Replay the displayed frame with the same pipelines, buffers and views.
        // A separate color target keeps readback independent of desktop scaling and occlusion.
        [[nodiscard]] static auto captureFrame(const Window& window, Size windowSize, Size pixels) -> std::expected<Image, Error>
        {
            constexpr auto code = ErrorCode::PresentationFailed;
            constexpr auto maxDimension = 8192;

            if (windowSize.width <= 0 || windowSize.height <= 0 || pixels.width <= 0 || pixels.height <= 0 || pixels.width > maxDimension
                || pixels.height > maxDimension)
            {
                return std::unexpected{Error{.code = code, .message = "Invalid test capture dimensions"}};
            }

            const auto surface = window.windowSurface();

            if (!surface)
            {
                return std::unexpected{Error{.code = code, .message = "Cannot capture a closed window"}};
            }

            auto* device = surface->context->device.get();
            auto* native = surface->window.get();
            SDL_GPUTextureCreateInfo info{};
            info.type = SDL_GPU_TEXTURETYPE_2D;
            info.format = SDL_GetGPUSwapchainTextureFormat(device, native);

            if (info.format != SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM && info.format != SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM)
            {
                return std::unexpected{Error{.code = code, .message = "Frame capture requires a BGRA8 or RGBA8 swapchain"}};
            }

            info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
            info.width = static_cast<Uint32>(pixels.width);
            info.height = static_cast<Uint32>(pixels.height);
            info.layer_count_or_depth = 1;
            info.num_levels = 1;
            const GPUTexture texture{SDL_CreateGPUTexture(device, &info), {device}};

            if (!texture)
            {
                return SDLError(code, "SDL_CreateGPUTexture");
            }

            CommandBuffer commands{SDL_AcquireGPUCommandBuffer(device), SDL_CancelGPUCommandBuffer};

            if (!commands)
            {
                return SDLError(code, "SDL_AcquireGPUCommandBuffer");
            }

            SDL_GPUColorTargetInfo target{};
            target.texture = texture.get();

            if (auto result = surface->renderer.recordFrame(device, commands.get(), target, windowSize, pixels, surface->logicalSize); !result)
            {
                return std::unexpected{std::move(result.error())};
            }

            auto image = DownloadTexture(device, std::move(commands), texture.get(), pixels, code);

            if (!image)
            {
                return image;
            }

            if (info.format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM)
            {
                for (auto& pixel : image->pixels())
                {
                    std::swap(pixel.r, pixel.b);
                }
            }

            return image;
        }
    };
}

namespace
{
    // A texture shares its resource only with sprites, so take it from one that was recorded.
    [[nodiscard]] auto Resource(const fungl::Texture& texture) -> std::shared_ptr<const fungl::detail::TextureResource>
    {
        fungl::DrawList list;
        list.draw(fungl::Sprite{.texture = texture});
        return std::get<std::shared_ptr<const fungl::detail::TextureResource>>(fungl::detail::MaterialRuns(list).front().source);
    }
}

namespace test
{
    extern "C++" auto BeginCapture(const fungl::Window& window) noexcept -> void
    {
        fungl::detail::WindowTestAccess::beginCapture(window);
    }

    extern "C++" auto HasCaptureOwner(const fungl::Window& window) noexcept -> bool
    {
        return fungl::detail::WindowTestAccess::hasCaptureOwner(window);
    }

    extern "C++" auto LastRenderStats(const fungl::RenderTarget& target) noexcept -> RenderStats
    {
        return fungl::detail::WindowTestAccess::lastRenderStats(target);
    }

    extern "C++" auto GpuDriver(const fungl::RenderTarget& target) noexcept -> std::string_view
    {
        const auto* driver = SDL_GetGPUDeviceDriver(fungl::detail::WindowTestAccess::gpuDevice(target));
        return driver != nullptr ? driver : "unknown";
    }

    extern "C++" auto WaitForGpu(const fungl::RenderTarget& target) -> std::expected<void, fungl::Error>
    {
        if (!SDL_WaitForGPUIdle(fungl::detail::WindowTestAccess::gpuDevice(target)))
        {
            return fungl::detail::SDLError(fungl::ErrorCode::PresentationFailed, "SDL_WaitForGPUIdle");
        }

        return {};
    }

    extern "C++" auto StagingBytes(const fungl::Window& window) noexcept -> std::array<std::size_t, 2>
    {
        return fungl::detail::WindowTestAccess::stagingBytes(window);
    }

    extern "C++" auto KeepsSwapchainFormat(const fungl::Window& window) noexcept -> bool
    {
        return fungl::detail::WindowTestAccess::keepsSwapchainFormat(window);
    }

    extern "C++" auto SwitchPresentModeForAnotherFormat(fungl::Window& window) -> std::expected<void, fungl::Error>
    {
        return fungl::detail::WindowTestAccess::switchPresentModeForAnotherFormat(window);
    }

    extern "C++" auto SelectFragmentOrder(fungl::Window& window, std::size_t lastOffset) noexcept -> bool
    {
        return fungl::detail::WindowTestAccess::selectFragmentOrder(window, lastOffset);
    }

    extern "C++" auto LastSubmission(const fungl::Window& window) noexcept -> Submission
    {
        return fungl::detail::WindowTestAccess::lastSubmission(window);
    }

    extern "C++" auto ObservePending(fungl::Window& window) noexcept -> std::weak_ptr<const fungl::DrawList>
    {
        return fungl::detail::WindowTestAccess::observePending(window);
    }

    extern "C++" auto CaptureFrame(const fungl::Window& window, fungl::Size windowSize, fungl::Size pixels)
        -> std::expected<fungl::Image, fungl::Error>
    {
        return fungl::detail::WindowTestAccess::captureFrame(window, windowSize, pixels);
    }

    extern "C++" auto ObserveTexture(const fungl::Texture& texture) -> std::weak_ptr<const void>
    {
        return Resource(texture);
    }

    extern "C++" auto StagingBytes(const fungl::Texture& texture) -> std::array<std::size_t, 2>
    {
        return Resource(texture)->staging.sizes();
    }

    extern "C++" auto ResolveMapping(fungl::Size windowSize, std::optional<fungl::Size> logicalSize, std::initializer_list<fungl::RenderState> states)
        -> fungl::ViewMapping
    {
        fungl::detail::ResolvedState state{.extent = logicalSize.value_or(windowSize), .shader = {}};

        for (const auto& local : states)
        {
            state = fungl::detail::ResolveState(state, local);
        }

        return fungl::detail::MakeViewMapping(state, logicalSize);
    }

    extern "C++" auto PresentWait(std::chrono::nanoseconds elapsed, float refreshRate) noexcept -> std::chrono::nanoseconds
    {
        return fungl::detail::PresentWait(elapsed, refreshRate);
    }

    extern "C++" auto MapRoot(fungl::Size windowSize, std::optional<fungl::Size> logicalSize, fungl::Size pixels,
                              std::optional<fungl::Viewport> viewport) -> std::pair<fungl::Transform2D, std::array<int, 4>>
    {
        const fungl::detail::RootMapping mapping{windowSize, logicalSize};
        const auto state = fungl::detail::ResolveState({.extent = logicalSize.value_or(windowSize), .shader = {}}, {.viewport = viewport});
        return {mapping.transform(), mapping.scissor(state.clip, pixels)};
    }
}
