module fungl.assets;

import std;
import fungl;

extern "C++" namespace fungl::assets
{
    namespace
    {
        [[nodiscard]] auto ValidPath(const std::filesystem::path& path) -> bool
        {
            return !std::empty(path) && !path.native().contains(std::filesystem::path::value_type{});
        }

        [[nodiscard]] auto LoadFont(const std::filesystem::path& path, float size) -> std::expected<Font, Error>
        {
            constexpr auto code = ErrorCode::FontLoadFailed;

            // Some systems let a directory open as a stream with a meaningless end position.
            std::error_code error;

            if (!ValidPath(path) || !std::filesystem::is_regular_file(path, error))
            {
                return std::unexpected{Error{.code = code, .message = error ? error.message() : "Expected a regular font file"}};
            }

            // A face can read more glyphs later, even after the file has been overwritten.
            std::ifstream file{path, std::ios::binary | std::ios::ate};
            const std::streamoff length = file.tellg();

            if (length <= 0 || std::cmp_greater(length, std::string{}.max_size()) || !std::in_range<std::streamsize>(length))
            {
                return std::unexpected{Error{.code = code, .message = "Cannot open font file or invalid file size"}};
            }

            std::string bytes(static_cast<std::size_t>(length), '\0');

            if (!file.seekg(0).read(std::data(bytes), length))
            {
                return std::unexpected{Error{.code = code, .message = "Cannot read font file"}};
            }

            return Font::create(std::as_bytes(std::span{bytes}), size);
        }

        [[nodiscard]] auto Upload(const Image& image, TextureOptions options) -> std::expected<std::shared_ptr<const Texture>, Error>
        {
            return Texture::create(image, options).transform([](Texture texture) { return std::make_shared<const Texture>(std::move(texture)); });
        }
    }

    auto Cache::image(const std::filesystem::path& path) -> std::expected<std::shared_ptr<const Image>, Error>
    {
        const auto found = pictures_.find(path);

        if (found != std::end(pictures_))
        {
            return found->second.image;
        }

        return reloadImage(path);
    }

    auto Cache::reloadImage(const std::filesystem::path& path) -> std::expected<std::shared_ptr<const Image>, Error>
    {
        auto decoded = Image::create(path);

        if (!decoded)
        {
            return std::unexpected{std::move(decoded.error())};
        }

        auto snapshot = std::make_shared<const Image>(std::move(*decoded));
        pictures_.insert_or_assign(path, Picture{.image = snapshot, .textures = {}});
        return snapshot;
    }

    auto Cache::texture(const std::filesystem::path& path, TextureOptions options) -> std::expected<std::shared_ptr<const Texture>, Error>
    {
        const auto found = pictures_.find(path);

        if (found == std::end(pictures_))
        {
            return reloadTexture(path, options);
        }

        auto& [source, textures] = found->second;
        const auto match = std::ranges::find(textures, options, &Texture::options);

        if (match != std::end(textures))
        {
            return *match;
        }

        auto uploaded = Upload(*source, options);

        if (uploaded)
        {
            textures.push_back(*uploaded);
        }

        return uploaded;
    }

    auto Cache::reloadTexture(const std::filesystem::path& path, TextureOptions options) -> std::expected<std::shared_ptr<const Texture>, Error>
    {
        auto decoded = Image::create(path);

        if (!decoded)
        {
            return std::unexpected{std::move(decoded.error())};
        }

        return replaceTexture(path, std::move(*decoded), options);
    }

    auto Cache::replaceTexture(const std::filesystem::path& path, Image image, TextureOptions options)
        -> std::expected<std::shared_ptr<const Texture>, Error>
    {
        if (!ValidPath(path))
        {
            return std::unexpected{Error{.code = ErrorCode::ImageLoadFailed, .message = "Invalid image path"}};
        }

        auto uploaded = Upload(image, options);

        if (uploaded)
        {
            pictures_.insert_or_assign(path, Picture{.image = std::make_shared<const Image>(std::move(image)), .textures = {*uploaded}});
        }

        return uploaded;
    }

    auto Cache::font(const std::filesystem::path& path, float size) -> std::expected<std::shared_ptr<const Font>, Error>
    {
        const auto found = fonts_.find(path);

        // NaN would compare equivalent to any key in the ordered map.
        if (found != std::end(fonts_) && std::isfinite(size))
        {
            const auto& sizes = found->second;

            if (const auto match = sizes.find(size); match != std::end(sizes))
            {
                return match->second;
            }
        }

        return reloadFont(path, size);
    }

    auto Cache::reloadFont(const std::filesystem::path& path, float size) -> std::expected<std::shared_ptr<const Font>, Error>
    {
        auto opened = LoadFont(path, size);

        if (!opened)
        {
            return std::unexpected{std::move(opened.error())};
        }

        auto snapshot = std::make_shared<const Font>(std::move(*opened));
        fonts_[path].insert_or_assign(size, snapshot);
        return snapshot;
    }

    auto Cache::invalidate(const std::filesystem::path& path) -> void
    {
        pictures_.erase(path);
        fonts_.erase(path);
    }

    auto Cache::clear() noexcept -> void
    {
        pictures_.clear();
        fonts_.clear();
    }
}
