#ifndef FUNGL_EXAMPLE_METEORCOURIER_SHIP_H
#define FUNGL_EXAMPLE_METEORCOURIER_SHIP_H

import std;
import fungl;

struct Ship
{
    fungl::Texture texture;
    bool custom{};

    [[nodiscard]] static auto create(const std::filesystem::path& path) -> std::expected<Ship, fungl::Error>;

private:
    Ship(fungl::Texture sprite, bool useCustom);
};

#endif
