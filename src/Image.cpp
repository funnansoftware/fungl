module;

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>

module fungl;

import std;
import :file;
import :sdl_error;

namespace fungl
{
    namespace
    {
        static_assert(std::is_trivially_copyable_v<Pixel> && sizeof(Pixel) == 4);

        [[nodiscard]] auto PixelCount(Size size) -> std::expected<std::size_t, Error>
        {
            if (size.width <= 0 || size.height <= 0)
            {
                return std::unexpected{Error{.code = ErrorCode::InvalidImage, .message = "Image dimensions must be positive"}};
            }

            // Validate the byte count before multiplying, including on 32-bit WebAssembly.
            constexpr auto maxPixels = std::numeric_limits<std::uint32_t>::max() / sizeof(Pixel);
            const auto width = static_cast<std::size_t>(size.width);
            const auto height = static_cast<std::size_t>(size.height);

            if (width > maxPixels / height)
            {
                return std::unexpected{Error{.code = ErrorCode::InvalidImage, .message = "Image exceeds the pixel buffer size limit"}};
            }

            return width * height;
        }

        [[nodiscard]] auto DecodeImage(SDL_IOStream* stream) -> std::expected<Image, Error>
        {
            using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
            Surface surface{IMG_Load_IO(stream, false), SDL_DestroySurface};

            if (!surface)
            {
                return detail::sdlError(ErrorCode::ImageLoadFailed, "IMG_Load_IO");
            }

            if (surface->format != SDL_PIXELFORMAT_RGBA32 || SDL_SurfaceHasColorKey(surface.get()))
            {
                Surface converted{SDL_ConvertSurface(surface.get(), SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface};

                if (!converted)
                {
                    return detail::sdlError(ErrorCode::ImageLoadFailed, "SDL_ConvertSurface");
                }

                surface = std::move(converted);
            }

            auto image = Image::create(Size{.width = surface->w, .height = surface->h});

            if (!image)
            {
                return image;
            }

            if (!SDL_LockSurface(surface.get()))
            {
                return detail::sdlError(ErrorCode::ImageLoadFailed, "SDL_LockSurface");
            }

            const std::unique_ptr<SDL_Surface, decltype(&SDL_UnlockSurface)> lock{surface.get(), SDL_UnlockSurface};
            const auto width = static_cast<std::size_t>(surface->w);
            const auto height = static_cast<std::size_t>(surface->h);
            const auto pitch = static_cast<std::size_t>(surface->pitch);
            const std::span source{static_cast<const std::byte*>(surface->pixels), height * pitch};
            const auto destination = image->pixels();

            for (std::size_t y = 0; y < height; ++y)
            {
                const auto row = destination.subspan(y * width, width);
                std::memcpy(std::data(row), std::data(source.subspan(y * pitch, row.size_bytes())), row.size_bytes());
            }

            return image;
        }

        [[nodiscard]] auto EncodePngStream(const Image& image) -> std::expected<detail::File, Error>
        {
            constexpr auto code = ErrorCode::ImageSaveFailed;
            const auto [width, height] = image.size();

            if (width == 0 || width > std::numeric_limits<int>::max() / static_cast<int>(sizeof(Pixel)))
            {
                return std::unexpected{Error{.code = code, .message = "Invalid image dimensions for PNG encoding"}};
            }

            // SDL borrows mutable storage. Keep the caller's pixels read-only.
            auto buffer = image;
            const auto pitch = width * static_cast<int>(sizeof(Pixel));
            const std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface{
                SDL_CreateSurfaceFrom(width, height, SDL_PIXELFORMAT_RGBA32, std::data(buffer.pixels()), pitch), SDL_DestroySurface};

            if (!surface)
            {
                return detail::sdlError(code, "SDL_CreateSurfaceFrom");
            }

            detail::File stream{SDL_IOFromDynamicMem(), SDL_CloseIO};

            if (!stream)
            {
                return detail::sdlError(code, "SDL_IOFromDynamicMem");
            }

            if (!IMG_SavePNG_IO(surface.get(), stream.get(), false))
            {
                return detail::sdlError(code, "IMG_SavePNG_IO");
            }

            return stream;
        }

        // The stream owns these bytes and must remain alive while they are read.
        [[nodiscard]] auto PngBytes(const detail::File& stream) -> std::expected<std::span<const std::byte>, Error>
        {
            constexpr auto code = ErrorCode::ImageSaveFailed;
            const auto byteCount = SDL_GetIOSize(stream.get());

            if (byteCount < 0)
            {
                return detail::sdlError(code, "SDL_GetIOSize");
            }

            if (byteCount == 0)
            {
                return std::unexpected{Error{.code = code, .message = "PNG encoder produced no data"}};
            }

            const auto properties = SDL_GetIOProperties(stream.get());

            if (properties == 0)
            {
                return detail::sdlError(code, "SDL_GetIOProperties");
            }

            const auto* bytes = static_cast<const std::byte*>(SDL_GetPointerProperty(properties, SDL_PROP_IOSTREAM_DYNAMIC_MEMORY_POINTER, nullptr));

            if (bytes == nullptr)
            {
                return std::unexpected{Error{.code = code, .message = "PNG stream has no backing storage"}};
            }

            return std::span{bytes, static_cast<std::size_t>(byteCount)};
        }
    }

    auto Image::create(Size size, Pixel fill) -> std::expected<Image, Error>
    {
        auto count = PixelCount(size);

        if (!count)
        {
            return std::unexpected{std::move(count.error())};
        }

        return Image{size, std::vector<Pixel>(*count, fill)};
    }

    auto Image::create(Size size, std::span<const Pixel> pixels) -> std::expected<Image, Error>
    {
        auto count = PixelCount(size);

        if (!count)
        {
            return std::unexpected{std::move(count.error())};
        }

        if (std::size(pixels) != *count)
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidImage, .message = "Pixel count does not match the image dimensions"}};
        }

        return Image{size, {std::begin(pixels), std::end(pixels)}};
    }

    auto Image::create(const std::filesystem::path& path) -> std::expected<Image, Error>
    {
        auto file = detail::openFile(path, ErrorCode::ImageLoadFailed);

        if (!file)
        {
            return std::unexpected{std::move(file.error())};
        }

        return DecodeImage(file->get());
    }

    auto Image::create(std::span<const std::byte> encoded) -> std::expected<Image, Error>
    {
        if (std::empty(encoded))
        {
            return std::unexpected{Error{.code = ErrorCode::ImageLoadFailed, .message = "Image data is empty"}};
        }

        const detail::File stream{SDL_IOFromConstMem(std::data(encoded), std::size(encoded)), SDL_CloseIO};

        if (!stream)
        {
            return detail::sdlError(ErrorCode::ImageLoadFailed, "SDL_IOFromConstMem");
        }

        return DecodeImage(stream.get());
    }

    auto Image::pixelIndex(int x, int y) const -> std::expected<std::size_t, Error>
    {
        const auto [width, height] = size();

        if (x < 0 || y < 0 || x >= width || y >= height)
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidImage, .message = "Pixel coordinates are outside the image"}};
        }

        return (static_cast<std::size_t>(y) * static_cast<std::size_t>(width)) + static_cast<std::size_t>(x);
    }

    auto Image::getPixel(int x, int y) const -> std::expected<Pixel, Error>
    {
        return pixelIndex(x, y).transform([this](std::size_t index) { return pixels_.at(index); });
    }

    auto Image::setPixel(int x, int y, Pixel pixel) -> std::expected<void, Error>
    {
        return pixelIndex(x, y).transform([this, pixel](std::size_t index) { pixels_.at(index) = pixel; });
    }

    auto Image::encodePng() const -> std::expected<std::vector<std::byte>, Error>
    {
        auto stream = EncodePngStream(*this);
        return stream.and_then(PngBytes).transform([](std::span<const std::byte> bytes)
                                                   { return std::vector<std::byte>{std::begin(bytes), std::end(bytes)}; });
    }

    auto Image::savePng(const std::filesystem::path& path) const -> std::expected<void, Error>
    {
        // Finish encoding before opening the destination for replacement.
        auto stream = EncodePngStream(*this);
        auto encoded = stream.and_then(PngBytes);

        if (!encoded)
        {
            return std::unexpected{std::move(encoded.error())};
        }

        constexpr auto code = ErrorCode::ImageSaveFailed;
        auto file = detail::openFile(path, code, "wb");

        if (!file)
        {
            return std::unexpected{std::move(file.error())};
        }

        if (SDL_WriteIO(file->get(), std::data(*encoded), std::size(*encoded)) != std::size(*encoded))
        {
            return detail::sdlError(code, "SDL_WriteIO");
        }

        if (!SDL_CloseIO(file->release()))
        {
            return detail::sdlError(code, "SDL_CloseIO");
        }

        return {};
    }
}
