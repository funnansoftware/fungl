#pragma once

import std;
import fungl;

[[nodiscard]] auto MakeSky() -> std::expected<fungl::Texture, fungl::Error>;
