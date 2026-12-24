export module fungl:shader_code;

import std;

export namespace fungl
{
    // Only the active backend's code is needed during Shader::create.
    struct ShaderCode
    {
        std::span<const std::uint8_t> spirv{};
        std::span<const std::uint8_t> dxil{};
        std::span<const std::uint8_t> msl{};
        std::span<const std::uint8_t> wgsl{};
        std::string_view entryPoint{};
    };
}
