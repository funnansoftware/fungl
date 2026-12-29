export module fungl:texture;

import std;
import :error;
import :image;
import :size;
export import :texture_options;
import :texture_rect;

namespace fungl::detail
{
    struct TextureResource;
}

export namespace fungl
{
    // Copies share one GPU texture. An update shows through all of them.
    class Texture
    {
    public:
        // A repeating texture tiles at the image boundaries with either filter.
        [[nodiscard]] static auto create(const Image& image, TextureOptions options = {}) -> std::expected<Texture, Error>;
        [[nodiscard]] auto size() const noexcept -> Size;
        [[nodiscard]] auto options() const noexcept -> TextureOptions;
        // Replace the pixels of an uploaded texture with a matching image. Only a RenderTexture can write to its output.
        [[nodiscard]] auto update(const Image& image) -> std::expected<void, Error>;
        // Copy the same nonempty, in-bounds rectangle from a matching image. Other texels keep their values.
        [[nodiscard]] auto update(const Image& image, TextureRect region) -> std::expected<void, Error>;

    private:
        friend class RenderTexture;
        friend struct Sprite;

        explicit Texture(std::shared_ptr<detail::TextureResource> resource) noexcept : resource_{std::move(resource)}
        {
        }

        std::shared_ptr<detail::TextureResource> resource_;
    };
}
