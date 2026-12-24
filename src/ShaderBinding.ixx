export module fungl:shader_binding;

import std;
import :error;

namespace fungl::detail
{
    struct BoundShader;
    struct ShaderAccess;
}

export namespace fungl
{
    enum class ShaderInput : std::uint8_t
    {
        Fill,
        Sprite,
        Text
    };

    class Shader;

    // A copy keeps both the compiled pipelines and this parameter version alive.
    // A default binding explicitly selects the built-in pipelines.
    class ShaderBinding
    {
    public:
        ShaderBinding() noexcept = default;

        [[nodiscard]] auto isBuiltin() const noexcept -> bool
        {
            return !binding_;
        }

        [[nodiscard]] auto supports(ShaderInput input) const noexcept -> bool;

        [[nodiscard]] auto operator==(const ShaderBinding& other) const noexcept -> bool
        {
            return binding_ == other.binding_ || (binding_ && other.binding_ && equivalent(other));
        }

    private:
        friend class Shader;
        friend struct detail::ShaderAccess;

        explicit ShaderBinding(std::shared_ptr<const detail::BoundShader> binding) noexcept : binding_{std::move(binding)}
        {
        }

        [[nodiscard]] auto equivalent(const ShaderBinding& other) const noexcept -> bool;

        std::shared_ptr<const detail::BoundShader> binding_;
    };
}

namespace fungl::detail
{
    [[nodiscard]] extern auto IncompatibleShader(ShaderInput input) -> Error;
}
