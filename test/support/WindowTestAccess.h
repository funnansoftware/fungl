#pragma once

#ifndef FUNGL_WINDOW_TEST_ACCESS_IMPLEMENTATION
import std;
import fungl;
#endif

// Give the test bridge global linkage even in the fungl implementation unit.
namespace test
{
    extern "C++" struct RenderStats
    {
        std::size_t draws{};
        std::size_t pipelineBinds{};
        std::size_t vertexPushes{};
        std::size_t fragmentPushes{};
        std::size_t passes{};
        // Vertex buffer copies and their total size, including gaps between merged edits.
        std::size_t uploads{};
        std::size_t uploadBytes{};
        std::size_t textureBinds{};
        // Textures created for text.
        std::size_t textTextures{};
    };

    extern "C++" [[nodiscard]] auto LastRenderStats(const fungl::RenderTarget& target) noexcept -> RenderStats;
    extern "C++" [[nodiscard]] auto GpuDriver(const fungl::RenderTarget& target) noexcept -> std::string_view;
    extern "C++" [[nodiscard]] auto WaitForGpu(const fungl::RenderTarget& target) -> std::expected<void, fungl::Error>;

    // Exercise drag ownership without moving the desktop pointer into the test window.
    extern "C++" auto BeginCapture(const fungl::Window& window) noexcept -> void;
    extern "C++" [[nodiscard]] auto HasCaptureOwner(const fungl::Window& window) noexcept -> bool;

    // Bytes in the staging buffers for large and small uploads of text.
    extern "C++" [[nodiscard]] auto StagingBytes(const fungl::Window& window) noexcept -> std::array<std::size_t, 2>;

    // Shaders are checked against the format captured when the window was created.
    extern "C++" [[nodiscard]] auto KeepsSwapchainFormat(const fungl::Window& window) noexcept -> bool;

    // Switch to VSync as Window::setPresentMode does, but as if the pipelines needed a format no swapchain has.
    extern "C++" [[nodiscard]] auto SwitchPresentModeForAnotherFormat(fungl::Window& window) -> std::expected<void, fungl::Error>;

    extern "C++" [[nodiscard]] auto SelectFragmentOrder(fungl::Window& window, std::size_t lastOffset) noexcept -> bool;

    // Compare queued submissions only while both snapshots are pending.
    extern "C++" struct Submission
    {
        const void* geometry{};
        std::uint64_t revision{};
        const void* views{};
        std::size_t ranges{};
        std::size_t textures{};
    };

    extern "C++" [[nodiscard]] auto LastSubmission(const fungl::Window& window) noexcept -> Submission;
    extern "C++" [[nodiscard]] auto ObservePending(fungl::Window& window) noexcept -> std::weak_ptr<const fungl::DrawList>;
    extern "C++" inline constexpr fungl::Size CaptureSize{.width = 256, .height = 128};
    extern "C++" [[nodiscard]] auto CaptureFrame(const fungl::Window& window, fungl::Size windowSize = CaptureSize, fungl::Size pixels = CaptureSize)
        -> std::expected<fungl::Image, fungl::Error>;
    // Expires once nothing keeps the texture's GPU memory alive.
    extern "C++" [[nodiscard]] auto ObserveTexture(const fungl::Texture& texture) -> std::weak_ptr<const void>;
    // Bytes in the staging buffers for large and small updates.
    extern "C++" [[nodiscard]] auto StagingBytes(const fungl::Texture& texture) -> std::array<std::size_t, 2>;
    extern "C++" [[nodiscard]] auto ResolveMapping(fungl::Size windowSize, std::optional<fungl::Size> logicalSize,
                                                   std::initializer_list<fungl::RenderState> states = {}) -> fungl::ViewMapping;
    extern "C++" [[nodiscard]] auto PresentWait(std::chrono::nanoseconds elapsed, float refreshRate) noexcept -> std::chrono::nanoseconds;
    extern "C++" [[nodiscard]] auto MapRoot(fungl::Size windowSize, std::optional<fungl::Size> logicalSize, fungl::Size pixels,
                                            std::optional<fungl::Viewport> viewport = {}) -> std::pair<fungl::Transform2D, std::array<int, 4>>;
}
