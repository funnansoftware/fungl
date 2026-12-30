module;

#include <SDL3/SDL.h>

module fungl;

import std;
import :blend_mode;
import :context;
import :renderer;
import :shader_program;
import :render_surface;

namespace fungl
{
    namespace
    {
        [[nodiscard]] auto CompileFragment(SDL_GPUDevice* device, detail::ShaderTarget format, ShaderInput input, const ShaderCode& source,
                                           bool usesParameters) -> std::expected<detail::BlendPipelines, Error>
        {
            const auto formats = SDL_GetGPUShaderFormats(device);
            SDL_GPUShaderCreateInfo info{};
            std::span<const std::uint8_t> code;

#ifdef __EMSCRIPTEN__
            info.format = SDL_GPU_SHADERFORMAT_WGSL;
            code = source.wgsl;
#elifdef __APPLE__
            info.format = SDL_GPU_SHADERFORMAT_MSL;
            code = source.msl;
#else
            if ((formats & SDL_GPU_SHADERFORMAT_SPIRV) != 0)
            {
                info.format = SDL_GPU_SHADERFORMAT_SPIRV;
                code = source.spirv;
            }
            else
            {
                info.format = SDL_GPU_SHADERFORMAT_DXIL;
                code = source.dxil;
            }
#endif

            if (std::empty(code) || (formats & info.format) == 0)
            {
                return std::unexpected{Error{.code = ErrorCode::ShaderCreationFailed, .message = "Missing fragment code for the active GPU backend"}};
            }

            constexpr std::array names{"fragmentMain", "texturedMain", "maskMain"};
            const std::string entry{std::empty(source.entryPoint) ? std::string_view{names[std::to_underlying(input)]} : source.entryPoint};

            if (entry.contains('\0'))
            {
                return std::unexpected{Error{.code = ErrorCode::ShaderCreationFailed, .message = "Shader entry point contains a null character"}};
            }

            // Native source backends expect a terminating null. SPIR-V needs
            // aligned 32-bit words even when supplied by an embedded byte array.
            std::vector<Uint8> text;
            std::vector<std::uint32_t> words;
            const void* data = std::data(code);

            if (info.format == SDL_GPU_SHADERFORMAT_SPIRV)
            {
                constexpr auto wordSize = sizeof(std::uint32_t);
                constexpr auto headerSize = 5 * wordSize;
                constexpr auto magic = 0x07230203U;

                if (std::size(code) < headerSize || std::size(code) % wordSize != 0)
                {
                    return std::unexpected{Error{.code = ErrorCode::ShaderCreationFailed, .message = "Invalid SPIR-V code size"}};
                }

                words.resize(std::size(code) / wordSize);
                std::memcpy(std::data(words), std::data(code), std::size(code));

                if (words.front() != magic)
                {
                    return std::unexpected{Error{.code = ErrorCode::ShaderCreationFailed, .message = "Invalid SPIR-V header"}};
                }

                data = std::data(words);
            }
            else if (info.format == SDL_GPU_SHADERFORMAT_DXIL)
            {
                constexpr auto headerSize = 32UZ;
                constexpr std::string_view signature{"DXBC"};

                if (std::size(code) < headerSize || std::memcmp(std::data(code), std::data(signature), std::size(signature)) != 0)
                {
                    return std::unexpected{Error{.code = ErrorCode::ShaderCreationFailed, .message = "Invalid DXIL container"}};
                }
            }
            else
            {
                text.reserve(std::size(code) + 1);
                text.append_range(code);
                text.push_back(0);
                data = std::data(text);
            }

            info.code = static_cast<const Uint8*>(data);
            info.code_size = std::size(code);
            info.entrypoint = entry.c_str();
            info.stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
            info.num_uniform_buffers = usesParameters ? 1 : 0;
            info.num_samplers = input == ShaderInput::Fill ? 0 : 1;
            return detail::CreateFragmentPipelines(device, format, info);
        }
    }

    auto Shader::create(const RenderTarget& target, const Description& description) -> std::expected<Shader, Error>
    {
        if (!target.isOpen())
        {
            return std::unexpected{Error{.code = ErrorCode::WindowOperationFailed, .message = "Shader::create requires an open render target"}};
        }

        // Use whole 16-byte slots within the portable uniform block limit.
        // SDL's Vulkan backend binds only 4 KiB of each pushed block.
        constexpr auto slotSize = 16UZ;
        constexpr auto maxParameterSize = 4UZ * 1024;
        const auto parameterSize = description.parameterSize;

        if (parameterSize > maxParameterSize || parameterSize % slotSize != 0)
        {
            return std::unexpected{
                Error{.code = ErrorCode::ShaderCreationFailed, .message = "Shader parameter size must be a multiple of 16 bytes up to 4 KiB"}};
        }

        const auto surface = target.surface_;
        const std::array sources{description.fill, description.sprite, description.text};
        const auto reorderable = description.reorderable;
        auto program = std::make_shared<detail::ShaderProgram>();
        program->device = {surface->context, surface->context->device.get()};
        program->target = surface->renderer.shaderTarget();
        program->parameterSize = parameterSize;
        program->reorderable = reorderable;

        for (const auto input : {ShaderInput::Fill, ShaderInput::Sprite, ShaderInput::Text})
        {
            const auto index = std::to_underlying(input);
            const auto& source = sources[index];

            if (std::empty(source.spirv) && std::empty(source.dxil) && std::empty(source.msl) && std::empty(source.wgsl)
                && std::empty(source.entryPoint))
            {
                continue;
            }

            auto pipelines = CompileFragment(program->device.get(), program->target, input, source, program->parameterSize != 0);

            if (!pipelines)
            {
                return std::unexpected{std::move(pipelines.error())};
            }

            detail::StorePipelines(program->pipelines, input, std::move(*pipelines));
        }

        if (std::ranges::none_of(program->pipelines.front(), [](const auto& pipeline) { return pipeline != nullptr; }))
        {
            return std::unexpected{Error{.code = ErrorCode::ShaderCreationFailed, .message = "A shader needs at least one fragment program"}};
        }

        return Shader{std::move(program)};
    }

    auto Shader::bind(std::span<const std::byte> parameters) const -> std::expected<ShaderBinding, Error>
    {
        // An allocation handler can move or replace the shader. Keep the
        // validated program alive until the binding takes ownership.
        auto program = program_;

        if (!program)
        {
            return std::unexpected{Error{.code = ErrorCode::InvalidOperation, .message = "Cannot bind a moved-from shader"}};
        }

        if (std::size(parameters) != program->parameterSize)
        {
            return std::unexpected{
                Error{.code = ErrorCode::InvalidShaderParameters,
                      .message = std::format("Shader expects {} bytes of parameters, got {}", program->parameterSize, std::size(parameters))}};
        }

        auto binding = std::make_shared<detail::BoundShader>();
        binding->program = std::move(program);
        binding->parameters.assign_range(parameters);
        return ShaderBinding{std::move(binding)};
    }

    auto ShaderBinding::supports(ShaderInput input) const noexcept -> bool
    {
        const auto index = std::to_underlying(input);
        return index <= std::to_underlying(ShaderInput::Text) && (!binding_ || binding_->program->pipelines.front()[index] != nullptr);
    }

    auto ShaderBinding::equivalent(const ShaderBinding& other) const noexcept -> bool
    {
        return binding_->program == other.binding_->program && binding_->parameters == other.binding_->parameters;
    }

    auto detail::IncompatibleShader(ShaderInput input) -> Error
    {
        constexpr std::array names{"fill", "sprite", "text"};
        return {.code = ErrorCode::IncompatibleShader,
                .message = std::format("Shader does not support {} geometry", names[std::to_underlying(input)])};
    }
}
