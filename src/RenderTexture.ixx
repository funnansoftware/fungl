export module fungl:render_texture;

import std;
import :error;
import :image;
import :render_target;
import :size;
import :texture;

export namespace fungl
{
    class RenderTexture final : public RenderTarget
    {
    public:
        [[nodiscard]] static auto create(Size size, TextureOptions options = {}) -> std::expected<RenderTexture, Error>;

        // Resolve four samples per pixel to a regular texture on display(). Requires device support.
        [[nodiscard]] static auto createMultisampled(Size size, TextureOptions options = {}) -> std::expected<RenderTexture, Error>;

        ~RenderTexture() override = default;
        RenderTexture(const RenderTexture&) = delete;
        RenderTexture(RenderTexture&&) noexcept = default;
        auto operator=(const RenderTexture&) -> RenderTexture& = delete;
        auto operator=(RenderTexture&&) noexcept -> RenderTexture& = default;

        [[nodiscard]] auto size() const -> std::expected<Size, Error> override;
        [[nodiscard]] auto display() -> std::expected<void, Error> override;

        // Wait for all submitted work on the shared GPU device. Pending draws stay queued.
        [[nodiscard]] auto waitIdle() const -> std::expected<void, Error>;

        // Starts opaque black. Copies share the last displayed frame and keep it alive after this target is destroyed.
        [[nodiscard]] auto texture() const noexcept -> const Texture&;

        // Wait for a top-down, straight-alpha copy of the last displayed frame. Pending draws stay queued.
        [[nodiscard]] auto capture() const -> std::expected<Image, Error>;

    private:
        [[nodiscard]] static auto createTarget(Size size, TextureOptions options, bool multisampled) -> std::expected<RenderTexture, Error>;
        RenderTexture(std::shared_ptr<detail::RenderSurface> surface, Texture texture) noexcept;

        Texture texture_;
    };
}
