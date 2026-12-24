module;

#include <SDL3/SDL.h>

module fungl;

import std;
import :context;
import :renderer;
import :shader_program;
import :surface;

namespace fungl
{
    namespace
    {
        [[nodiscard]] auto CompileFragment(SDL_GPUDevice* device, SDL_Window* window, ShaderInput input, const ShaderCode& source,
                                           bool usesParameters) -> std::expected<detail::Pipeline, Error>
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
            std::string text;
            std::vector<std::uint32_t> words;
            info.code = std::data(code);
            info.code_size = std::size(code);

            if (info.format == SDL_GPU_SHADERFORMAT_SPIRV)
            {
                if (std::size(code) < 20 || std::size(code) % 4 != 0)
                {
                    return std::unexpected{Error{.code = ErrorCode::ShaderCreationFailed, .message = "Invalid SPIR-V code size"}};
                }

                words.resize(std::size(code) / 4);
                std::memcpy(std::data(words), std::data(code), std::size(code));

                if (words.front() != 0x07230203U)
                {
                    return std::unexpected{Error{.code = ErrorCode::ShaderCreationFailed, .message = "Invalid SPIR-V header"}};
                }

                info.code = reinterpret_cast<const Uint8*>(std::data(words));
            }
            else if (info.format == SDL_GPU_SHADERFORMAT_DXIL)
            {
                if (std::size(code) < 32 || std::memcmp(std::data(code), "DXBC", 4) != 0)
                {
                    return std::unexpected{Error{.code = ErrorCode::ShaderCreationFailed, .message = "Invalid DXIL container"}};
                }
            }
            else
            {
                text.assign(reinterpret_cast<const char*>(std::data(code)), std::size(code));
                info.code = reinterpret_cast<const Uint8*>(text.c_str());
            }

            info.entrypoint = entry.c_str();
            info.stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
            info.num_uniform_buffers = usesParameters ? 1 : 0;
            info.num_samplers = input == ShaderInput::Fill ? 0 : 1;
            return detail::CreateFragmentPipeline(device, window, info);
        }
    }

    auto Shader::create(const Window& window, const Description& description) -> std::expected<Shader, Error>
    {
        if (!window.isOpen())
        {
            return std::unexpected{Error{.code = ErrorCode::WindowOperationFailed, .message = "Shader::create requires an open window"}};
        }

        // Use whole 16-byte slots within the portable uniform block limit.
        const auto parameterSize = description.parameterSize;

        if (parameterSize > 16UZ * 1024 || parameterSize % 16 != 0)
        {
            return std::unexpected{
                Error{.code = ErrorCode::ShaderCreationFailed, .message = "Shader parameter size must be a multiple of 16 bytes up to 16 KiB"}};
        }

        const auto surface = window.surface_;
        const std::array sources{description.fill, description.sprite, description.text};
        const auto reorderable = description.reorderable;
        auto program = std::make_shared<detail::ShaderProgram>();
        program->device = {surface->context, surface->context->device.get()};
        program->target = surface->target;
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

            auto pipeline = CompileFragment(program->device.get(), surface->window.get(), input, source, program->parameterSize != 0);

            if (!pipeline)
            {
                return std::unexpected{std::move(pipeline.error())};
            }

            program->pipelines[index] = std::move(*pipeline);
        }

        if (std::ranges::none_of(program->pipelines, [](const auto& pipeline) { return pipeline != nullptr; }))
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
        return index <= std::to_underlying(ShaderInput::Text) && (!binding_ || binding_->program->pipelines[index] != nullptr);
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
