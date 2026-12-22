export module fungl:image;

import std;
import :error;
import :pixel;
import :size;

export namespace fungl
{
    class Image
    {
    public:
        [[nodiscard]] static auto create(Size size, Pixel fill = {}) -> std::expected<Image, Error>;
        [[nodiscard]] static auto create(Size size, std::span<const Pixel> pixels) -> std::expected<Image, Error>;

        // Braced arguments always mean a Size. MSVC could otherwise also build a path from two of them.
        [[nodiscard]] static auto create(const std::convertible_to<std::filesystem::path> auto& path) -> std::expected<Image, Error>
        {
            return load(path);
        }

        [[nodiscard]] static auto create(std::span<const std::byte> encoded) -> std::expected<Image, Error>;

        [[nodiscard]] auto size() const noexcept -> Size
        {
            return std::empty(pixels_) ? Size{} : size_;
        }

        // Rows run from top to bottom with no padding between them.
        [[nodiscard]] auto pixels() noexcept -> std::span<Pixel>
        {
            return pixels_;
        }

        [[nodiscard]] auto pixels() const noexcept -> std::span<const Pixel>
        {
            return pixels_;
        }

        [[nodiscard]] auto getPixel(int x, int y) const -> std::expected<Pixel, Error>;
        [[nodiscard]] auto setPixel(int x, int y, Pixel pixel) -> std::expected<void, Error>;
        [[nodiscard]] auto encodePng() const -> std::expected<std::vector<std::byte>, Error>;
        [[nodiscard]] auto savePng(const std::filesystem::path& path) const -> std::expected<void, Error>;

    private:
        Image(Size size, std::vector<Pixel> pixels) noexcept : pixels_{std::move(pixels)}, size_{size}
        {
        }

        [[nodiscard]] static auto load(const std::filesystem::path& path) -> std::expected<Image, Error>;
        [[nodiscard]] auto pixelIndex(int x, int y) const -> std::expected<std::size_t, Error>;

        std::vector<Pixel> pixels_;
        Size size_;
    };
}
