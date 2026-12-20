export module fungl:texture;

import std;
import :error;
import :image;
import :size;

namespace fungl::detail
{
    struct TextureResource;
}

export namespace fungl
{
    // Copies share one immutable GPU upload.
    class Texture
    {
    public:
        [[nodiscard]] static auto create(const Image& image) -> std::expected<Texture, Error>;
        [[nodiscard]] auto size() const noexcept -> Size;

    private:
        friend struct Sprite;

        explicit Texture(std::shared_ptr<const detail::TextureResource> resource) noexcept : resource_{std::move(resource)}
        {
        }

        std::shared_ptr<const detail::TextureResource> resource_;
    };
}
