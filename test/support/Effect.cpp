#include <cstddef>

#ifdef __EMSCRIPTEN__
#include "effectWgsl.h"
#elifdef __APPLE__
#include "fragmentEffectMsl.h"
#include "maskEffectMsl.h"
#include "mirrorEffectMsl.h"
#include "texturedEffectMsl.h"
#else
#include "fragmentEffectSpirv.h"
#include "maskEffectSpirv.h"
#include "mirrorEffectSpirv.h"
#include "texturedEffectSpirv.h"
#ifdef FUNGL_HAS_DXIL
#include "fragmentEffectDxil.h"
#include "maskEffectDxil.h"
#include "mirrorEffectDxil.h"
#include "texturedEffectDxil.h"
#endif
#endif

#include "Effect.h"

namespace test
{
    namespace
    {
        [[nodiscard]] auto MaskCode() -> fungl::ShaderCode
        {
            fungl::ShaderCode code{};
#ifdef __EMSCRIPTEN__
            code.wgsl = effectWgsl;
#elifdef __APPLE__
            code.msl = maskEffectMsl;
#else
            code.spirv = maskEffectSpirv;
#ifdef FUNGL_HAS_DXIL
            code.dxil = maskEffectDxil;
#endif
#endif
            return code;
        }
    }

    auto CreateEffect(const fungl::RenderTarget& target, bool fillOnly, std::size_t parameterSize, bool reorderable)
        -> std::expected<fungl::Shader, fungl::Error>
    {
        fungl::Shader::Description effect;
#ifdef __EMSCRIPTEN__
        effect.fill.wgsl = effectWgsl;
        effect.sprite.wgsl = effectWgsl;
#elifdef __APPLE__
        effect.fill.msl = fragmentEffectMsl;
        effect.sprite.msl = texturedEffectMsl;
#else
        effect.fill.spirv = fragmentEffectSpirv;
        effect.sprite.spirv = texturedEffectSpirv;
#ifdef FUNGL_HAS_DXIL
        effect.fill.dxil = fragmentEffectDxil;
        effect.sprite.dxil = texturedEffectDxil;
#endif
#endif
        effect.fill.entryPoint = "fragmentMain";
        effect.text = MaskCode();
        effect.parameterSize = parameterSize;
        effect.reorderable = reorderable;

        if (fillOnly)
        {
            effect.sprite = {};
            effect.text = {};
        }

        return fungl::Shader::create(target, effect);
    }

    auto CreateTextEffect(const fungl::RenderTarget& target) -> std::expected<fungl::Shader, fungl::Error>
    {
        return fungl::Shader::create(target, {.text = MaskCode(), .parameterSize = sizeof(std::array<float, 4>)});
    }

    auto CreateMirror(const fungl::RenderTarget& target) -> std::expected<fungl::Shader, fungl::Error>
    {
        fungl::Shader::Description mirror;
#ifdef __EMSCRIPTEN__
        mirror.sprite.wgsl = effectWgsl;
#elifdef __APPLE__
        mirror.sprite.msl = mirrorEffectMsl;
#else
        mirror.sprite.spirv = mirrorEffectSpirv;
#ifdef FUNGL_HAS_DXIL
        mirror.sprite.dxil = mirrorEffectDxil;
#endif
#endif
        mirror.sprite.entryPoint = "mirrorMain";
        mirror.parameterSize = sizeof(std::array<float, 4>);
        return fungl::Shader::create(target, mirror);
    }
}
