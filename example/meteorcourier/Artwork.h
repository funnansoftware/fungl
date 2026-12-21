#ifndef FUNGL_EXAMPLE_METEORCOURIER_ARTWORK_H
#define FUNGL_EXAMPLE_METEORCOURIER_ARTWORK_H

import std;
import fungl;

namespace art
{
    inline constexpr int TileSize = 16;

    [[nodiscard]] auto SpriteSheet() -> std::expected<fungl::Texture, fungl::Error>;
    [[nodiscard]] auto Rocket() -> std::expected<fungl::Image, fungl::Error>;
}

#endif
