export module fungl:asset_loader;

import std;
import :error;

export namespace fungl
{
    // One outstanding file per loader. The owner decodes the bytes and creates any GPU resources.
    class AssetLoader
    {
    public:
        [[nodiscard]] static auto create() -> std::expected<AssetLoader, Error>;

        ~AssetLoader();
        AssetLoader(const AssetLoader&) = delete;
        AssetLoader(AssetLoader&&) noexcept;
        auto operator=(const AssetLoader&) -> AssetLoader& = delete;
        auto operator=(AssetLoader&&) noexcept -> AssetLoader&;

        // Native builds read on a worker. The browser build reads an already staged virtual file here.
        [[nodiscard]] auto load(const std::filesystem::path& path) -> std::expected<void, Error>;
        // Remains true until poll consumes the bytes or error, or cancel discards the request.
        [[nodiscard]] auto pending() const -> bool;
        // Returns an empty optional while idle or reading. An empty file produces an engaged, empty vector.
        [[nodiscard]] auto poll() -> std::expected<std::optional<std::vector<std::byte>>, Error>;
        auto cancel() -> void;

    private:
        struct State;

        explicit AssetLoader(std::unique_ptr<State> state) noexcept;

        std::unique_ptr<State> state_;
    };
}
