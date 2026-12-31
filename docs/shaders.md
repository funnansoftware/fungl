# Fragment shaders

Use a [`Shader`](../src/Shader.ixx) to change the color of fills, sprites or
text. fungl still handles vertex transforms, clipping, textures, blending
and the draw schedule. A shader on a group runs for each draw. To apply an
effect to the whole group, draw it into a [render texture](../README.md#render-targets),
call `display()`, then apply a sprite shader when drawing the result to another target.

[Lines](../README.md#line-edges-widths-and-caps) with hard edges, local
widths and flat or square caps accept a custom fill shader, as do hard-edged
circles and ellipses. Smooth edges, pixel widths, round caps,
[arcs](../README.md#smooth-circles-ellipses-and-arcs),
[stroked paths](../README.md#reusable-stroked-paths) and
[path fills](../README.md#path-fills) require built-in shaders. Combining
any of these with a custom binding reports `IncompatibleShader` on
`display()`. To draw an analytic shape inside a custom shader scope, use
`target.draw(shape, {.shader = fungl::ShaderBinding{}})`.

## Tint a scene

Build the shader once for the target that receives the draw. The
[tint shader](../test/support/Effect.slang) multiplies each fragment's RGBA
by four floats. The
[fixture](../test/support/Effect.cpp) shows how to supply all three variants.
With a prepared shader, create a binding for each distinct set of parameters.

```cpp
auto Tint(fungl::scene::Scene& scene, fungl::scene::NodeId group,
          const fungl::Shader& shader) -> std::expected<void, fungl::Error>
{
    constexpr std::array tint{1.0F, 0.5F, 0.25F, 1.0F};
    const auto binding = shader.bind(std::as_bytes(std::span{tint}));

    if (!binding)
    {
        return std::unexpected{binding.error()};
    }

    return scene.setShader(group, *binding);
}
```

A binding retains the program that validated its parameters and owns a copy
of the bytes. Reuse it for as many nodes and frames as needed.
Changing the original array or creating another binding leaves
previous draws intact. A binding keeps its GPU resources alive, even after
the original shader and target are gone. Other targets can use it on the
same shared device with the same color target format and sample count.
A window's format can differ from a render texture's RGBA8 format. A
[multisampled render texture](../README.md#multisampled-render-textures)
uses four samples per pixel. If `display()` reports
`IncompatibleShader` for that reason, create the shader for the receiving target.

## Choose where it applies

| Goal | Operation |
| --- | --- |
| Apply an effect to one draw | `window.draw(ship, {.shader = flash})` |
| Apply it until scope exit | `const fungl::RenderScope effect{window, {.shader = flash}}` |
| Use the manual stack | `window.statePush({.shader = flash})` followed by a matching `window.statePop()` |
| Override a scene group or leaf | `scene.setShader(node, flash)` |
| Restore the built-in pipeline | `scene.setShader(node, fungl::ShaderBinding{})` |
| Follow the parent again | `scene.setShader(node, std::nullopt)` |

Check the result of each scene edit. A child inherits the current shader
even when it starts a new viewport. A local binding replaces the program
and its parameters together. `NodeInfo::shader` holds the local override.
An empty optional inherits. An engaged optional containing `ShaderBinding{}`
resets to the built-in shader for each kind of geometry.

## Create a shader

Pass a [`ShaderCode`](../src/ShaderCode.ixx) per supported input. Here is
a fill-only shader for Vulkan and D3D12. Supply trusted shader modules
compiled for fungl's vertex interface. The byte spans and entry point
strings need only live until `create` returns.

```cpp
[[nodiscard]] auto CreateTint(const fungl::RenderTarget& target, std::span<const std::uint8_t> spirv,
                              std::span<const std::uint8_t> dxil) -> std::expected<fungl::Shader, fungl::Error>
{
    return fungl::Shader::create(target, {
        .fill = {.spirv = spirv, .dxil = dxil},
        .parameterSize = 16
    });
}
```

Each supplied variant needs code for the active backend. Use `.spirv` for
Vulkan, `.dxil` for D3D12, `.msl` for Metal source or `.wgsl` for WebGPU
source. Set `.entryPoint` for a different function name. The
[test build](../test/CMakeLists.txt) compiles the example with Slang and
embeds the resulting modules as byte arrays. No shader compiler runs in
the drawing loop.

| Description field | Default entry point | Input and texture convention |
| --- | --- | --- |
| `fill` | `fragmentMain` | Interpolated RGBA. No sampler. Includes shapes, outlines and custom triangles. |
| `sprite` | `texturedMain` | RGBA and texel coordinates. Sample the sprite texture in slot 0. |
| `text` | `maskMain` | RGBA and texel coordinates. The red channel of the slot 0 mask gives coverage. |

Match the interpolants in [Triangle.slang](../src/Triangle.slang).
A custom `sprite` shader samples slot 0 with the texture's own filter and wrap.
Divide texel coordinates by the texture dimensions for normalized sampling.
Copy `leaveTexelEdge` from Triangle.slang to keep nearest filtering from tearing
where pixel centers meet texel edges.
Uploaded images use straight alpha. A `RenderTexture` stores premultiplied
RGB. For ordinary alpha compositing, divide the sampled RGB by its alpha
when positive and use zero RGB otherwise. Apply the tint and return straight
alpha from the custom shader.

All supplied variants share one parameter layout.
Use `parameterSize = 0` and `shader.bind()` for no parameters. Otherwise
provide a std140-compatible block at fragment uniform slot 0. fungl accepts
multiples of 16 bytes through 4 KiB and requires an exact byte count.
The example uses descriptor set 3 for uniforms and set 2 for the sampled
texture. Its DXIL variant uses register spaces 3 and 2 respectively.

## Validation and batching

`Shader::create` prepares pipelines for the supplied variants. Missing
code and invalid block sizes return `ShaderCreationFailed`. Driver failures
can also return `PipelineCreationFailed`. The application is responsible
for matching the compiled resource layout and entry points to its
description. fungl does not reflect or fully validate bytecode.
`bind` returns `InvalidShaderParameters` for a size mismatch.

A custom shader works with every [blend mode](../README.md#blend-modes).
`Shader::create` builds its pipelines for each, and the shader still outputs
straight alpha.

Use `binding.supports(fungl::ShaderInput::Text)` to check a variant before
drawing. An unsupported geometry kind reports `IncompatibleShader` at
`display()` in painter order. A rejected frame leaves the previous frame
available for redraw. Empty geometry needs no variant.

Consecutive ranges with matching state, geometry kind and texture can
share a draw. Bindings from the same shader compare equal when their
parameter bytes match. Separate retained layers keep their own vertex
buffers and can reuse the active pipeline and uniform values. Editing
only a shader binding leaves retained vertices untouched.

Custom shaders stop reordering by default, including when a group inherits
one from the window. Set `Shader::Description::reorderable` to `true` only
when the shader's output and side effects allow independent draws to run
in either order. This flag makes the shader eligible inside an
[optimized group](scene-graph.md#opt-in-render-ordering). The group still
needs its own opt-in, and the application must ensure its draws are safe
to reorder.
