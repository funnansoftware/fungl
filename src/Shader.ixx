export module fungl:shader;

import std;
import :error;
export import :shader_binding;
export import :shader_code;

namespace fungl::detail
{
    struct ShaderProgram;
}

export namespace fungl
{
    class RenderTarget;

    class Shader
    {
    public:
        struct Description
        {
            ShaderCode fill{};
            ShaderCode sprite{};
            ShaderCode text{};
            std::size_t parameterSize{};
            // Opt in only for shaders whose output and side effects allow reordering.
            bool reorderable{};
        };

        [[nodiscard]] static auto create(const RenderTarget& target, const Description& description) -> std::expected<Shader, Error>;
        [[nodiscard]] auto bind(std::span<const std::byte> parameters = {}) const -> std::expected<ShaderBinding, Error>;

    private:
        explicit Shader(std::shared_ptr<const detail::ShaderProgram> program) noexcept : program_{std::move(program)}
        {
        }

        std::shared_ptr<const detail::ShaderProgram> program_;
    };
}
