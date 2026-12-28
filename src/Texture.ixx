export module fungl:texture;

import std;
import :error;
import :image;
import :size;
export import :texture_options;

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
        // Repeat needs a width that uploads without row padding.
        [[nodiscard]] static auto create(const Image& image, TextureOptions options = {}) -> std::expected<Texture, Error>;
        [[nodiscard]] auto size() const noexcept -> Size;
        [[nodiscard]] auto options() const noexcept -> TextureOptions;
        // Replaces the pixels shared by every copy of this texture. The image must match size().
        [[nodiscard]] auto update(const Image& image) -> std::expected<void, Error>;

    private:
        friend struct Sprite;

        explicit Texture(std::shared_ptr<detail::TextureResource> resource) noexcept : resource_{std::move(resource)}
        {
        }

        std::shared_ptr<detail::TextureResource> resource_;
    };
}
