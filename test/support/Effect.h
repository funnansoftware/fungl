#pragma once

import std;
import fungl;

namespace test
{
    [[nodiscard]] auto CreateEffect(const fungl::Window& window, bool fillOnly = false, std::size_t parameterSize = sizeof(std::array<float, 4>),
                                    bool reorderable = false) -> std::expected<fungl::Shader, fungl::Error>;
}
