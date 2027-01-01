#pragma once

import std;
import fungl;

namespace test
{
    [[nodiscard]] auto CreateEffect(const fungl::RenderTarget& target, bool fillOnly = false,
                                    std::size_t parameterSize = sizeof(std::array<float, 4>), bool reorderable = false)
        -> std::expected<fungl::Shader, fungl::Error>;

    // Draw sprites with their columns in reverse. This needs the exact width of the image.
    [[nodiscard]] auto CreateMirror(const fungl::RenderTarget& target) -> std::expected<fungl::Shader, fungl::Error>;

    // Reject all fill and sprite submissions, including transparent geometry.
    [[nodiscard]] auto CreateTextEffect(const fungl::RenderTarget& target) -> std::expected<fungl::Shader, fungl::Error>;
}
