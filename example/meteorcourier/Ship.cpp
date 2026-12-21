#include "Ship.h"
#include "Artwork.h"

Ship::Ship(fungl::Texture sprite, bool useCustom) : texture{std::move(sprite)}, custom{useCustom}
{
}

auto Ship::create(const std::filesystem::path& path) -> std::expected<Ship, fungl::Error>
{
    const bool useCustom = !std::empty(path);
    auto image = useCustom ? fungl::Image::create(path) : art::Rocket();

    if (!image)
    {
        return std::unexpected{std::move(image.error())};
    }

    const auto [width, height] = image->size();

    if (width != art::TileSize || height != art::TileSize)
    {
        return std::unexpected{fungl::Error{.code = fungl::ErrorCode::InvalidImage, .message = "Use a 16x16 ship PNG exported from Pixel Painter."}};
    }

    if (std::ranges::none_of(image->pixels(), [](fungl::Pixel pixel) { return pixel.a != 0; }))
    {
        return std::unexpected{
            fungl::Error{.code = fungl::ErrorCode::InvalidImage, .message = "The ship is fully transparent. Paint at least one pixel."}};
    }

    auto uploaded = fungl::Texture::create(*image);

    if (!uploaded)
    {
        return std::unexpected{std::move(uploaded.error())};
    }

    return Ship{std::move(*uploaded), useCustom};
}
