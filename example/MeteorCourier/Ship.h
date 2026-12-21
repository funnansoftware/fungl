#pragma once

import std;
import fungl;

#include "Artwork.h"

struct Ship
{
    fungl::Texture texture;
    bool custom{};

    [[nodiscard]] static auto create(const std::filesystem::path& path) -> std::expected<Ship, fungl::Error>
    {
        const bool useCustom = !std::empty(path);
        auto image = useCustom ? fungl::Image::create(path) : makeRocket();

        if (!image)
        {
            return std::unexpected{std::move(image.error())};
        }

        const auto [width, height] = image->size();

        if (width != 16 || height != 16)
        {
            return std::unexpected{fungl::Error{fungl::ErrorCode::InvalidImage, "Use a 16x16 ship PNG exported from Pixel Painter."}};
        }

        if (std::ranges::none_of(image->pixels(), [](fungl::Pixel pixel) { return pixel.a != 0; }))
        {
            return std::unexpected{fungl::Error{fungl::ErrorCode::InvalidImage, "The ship is fully transparent. Paint at least one pixel."}};
        }

        auto uploaded = fungl::Texture::create(*image);

        if (!uploaded)
        {
            return std::unexpected{std::move(uploaded.error())};
        }

        return Ship{std::move(*uploaded), useCustom};
    }

private:
    Ship(fungl::Texture sprite, bool useCustom) : texture{std::move(sprite)}, custom{useCustom}
    {
    }
};
