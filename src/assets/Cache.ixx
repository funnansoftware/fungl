export module fungl.assets:cache;

import std;
import fungl;

// Keep the dotted module name out of the symbols exported by Windows shared builds.
export extern "C++" namespace fungl::assets
{
    // Owned by the application on the main thread. Handles outlive reloads and eviction.
    class Cache
    {
    public:
        Cache() = default;
        ~Cache() = default;
        Cache(const Cache&) = delete;
        Cache(Cache&&) = default;
        auto operator=(const Cache&) -> Cache& = delete;
        auto operator=(Cache&&) -> Cache& = default;

        [[nodiscard]] auto image(const std::filesystem::path& path) -> std::expected<std::shared_ptr<const Image>, Error>;
        [[nodiscard]] auto texture(const std::filesystem::path& path, TextureOptions options = {})
            -> std::expected<std::shared_ptr<const Texture>, Error>;
        [[nodiscard]] auto font(const std::filesystem::path& path, float size) -> std::expected<std::shared_ptr<const Font>, Error>;

        // Read again. A successful image or texture reload retires all previous texture variants for this path.
        [[nodiscard]] auto reloadImage(const std::filesystem::path& path) -> std::expected<std::shared_ptr<const Image>, Error>;
        [[nodiscard]] auto reloadTexture(const std::filesystem::path& path, TextureOptions options = {})
            -> std::expected<std::shared_ptr<const Texture>, Error>;
        [[nodiscard]] auto reloadFont(const std::filesystem::path& path, float size) -> std::expected<std::shared_ptr<const Font>, Error>;

        // Publish a decoded image (e.g. from AssetLoader) and its texture together after upload succeeds.
        [[nodiscard]] auto replaceTexture(const std::filesystem::path& path, Image image, TextureOptions options = {})
            -> std::expected<std::shared_ptr<const Texture>, Error>;

        auto invalidate(const std::filesystem::path& path) -> void;
        auto clear() noexcept -> void;

    private:
        struct Picture
        {
            std::shared_ptr<const Image> image;
            std::vector<std::shared_ptr<const Texture>> textures;
        };

        std::map<std::filesystem::path, Picture> pictures_;
        std::map<std::filesystem::path, std::map<float, std::shared_ptr<const Font>>> fonts_;
    };
}
