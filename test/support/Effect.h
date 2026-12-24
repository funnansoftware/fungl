#ifndef FUNGL_TEST_SUPPORT_EFFECT_H
#define FUNGL_TEST_SUPPORT_EFFECT_H

import std;
import fungl;

namespace test
{
    [[nodiscard]] auto CreateEffect(const fungl::Window& window, bool fillOnly = false, std::size_t parameterSize = sizeof(std::array<float, 4>),
                                    bool reorderable = false) -> std::expected<fungl::Shader, fungl::Error>;
}

#endif
