#ifndef FUNGL_EXAMPLE_METEORCOURIER_SKY_H
#define FUNGL_EXAMPLE_METEORCOURIER_SKY_H

import std;
import fungl;

[[nodiscard]] auto MakeSky() -> std::expected<fungl::Texture, fungl::Error>;

#endif
