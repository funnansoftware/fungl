// SDL_GPU vertex uniform slot 0 is in descriptor set 1.
[[vk::binding(0, 1)]]
cbuffer WindowTransform : register(b0, space1)
{
    float2 clipScale;
    float2 pixelScale;
    float4 linear;
    float2 translation;
    float coveragePadding;
    float4 viewportMask;
};

float4 clipPosition(float2 mapped)
{
    return float4(mapped * clipScale + float2(-1.0, 1.0), 0.0, 1.0);
}

#include "Analytic.slang"

#ifdef PATH_WGSL
// Path records and the texture below both use group 2, binding 0.
#include "Path.slang"
#else
struct Interpolants
{
    float4 position : SV_Position;
    float4 color : COLOR0;
    float2 texCoord : TEXCOORD0;
    // A separate semantic keeps TEXCOORD0 at WGSL location 1 for custom fragments.
    nointerpolation float4 mask : VIEWPORT0;
};

[shader("vertex")]
Interpolants vertexMain(float2 position : TEXCOORD0, float4 color : TEXCOORD1, float2 texCoord : TEXCOORD2)
{
    Interpolants output;
    float2 mapped = position * linear.xw + position.yx * linear.yz + translation;
    output.position = clipPosition(mapped);
    output.color = color;
    output.texCoord = texCoord;
    output.mask = viewportMask;
    return output;
}

[shader("fragment")]
float4 fragmentMain(Interpolants input) : SV_Target0
{
    clipViewport(input.position.xy, input.mask);
    return input.color;
}

#ifdef SEPARATE_SAMPLER
// Slang cannot query the size of a combined texture and sampler when it targets DXIL.
Texture2D sourceTexture : register(t0, space2);
SamplerState sourceSampler : register(s0, space2);
#else
// SDL_GPU binds the texture and sampler together on Vulkan and separately on WebGPU.
[[vk::binding(0, 2)]]
Sampler2D sourceTexture;
#endif

// Pixel centers can lie exactly on the edge between two texels, where rounding decides which one they show. A row,
// column or diagonal of such pixels would mix both. Take the texel right of the edge, or below a horizontal edge,
// as the top-left fill rule does at the border of a sprite.
float2 leaveTexelEdge(float2 texCoord)
{
    const float2 dx = ddx(texCoord);
    const float2 dy = ddy(texCoord);
    const float2 larger = max(abs(dx), abs(dy));
    const float2 smaller = min(abs(dx), abs(dy));
    const float2 edge = round(texCoord);

    // An edge in any other direction meets few pixel centers.
    const bool2 aligned = 1024.0 * min(smaller, larger - smaller) <= larger;
    // Rasterizers place corners in steps of 1/256 pixel. Stay within half a step, because a pixel farther from the
    // edge can show the last texel of a sprite's source region. A sprite that is drawn larger than about 8,000 pixels
    // can still tear, because its coordinates are too coarse for this.
    const bool2 onEdge = abs(texCoord - edge) <= larger / 512.0;
    // GPUs can round texture coordinates to 1/256 texel.
    const float2 inside = edge + sign(dx + 0.5 * dy) / 256.0;
    return select(and(aligned, onEdge), inside, texCoord);
}

// Read the size from the texture. SDL's WebGPU backend limits how many uniforms a frame can push.
float4 sampleTexels(float2 texCoord)
{
    uint width;
    uint height;
    sourceTexture.GetDimensions(width, height);
    const float2 uv = leaveTexelEdge(texCoord) * (1.0 / float2(width, height));
#ifdef SEPARATE_SAMPLER
    return sourceTexture.Sample(sourceSampler, uv);
#else
    return sourceTexture.Sample(uv);
#endif
}

[shader("fragment")]
float4 texturedMain(Interpolants input) : SV_Target0
{
    // Sample before discarding so the texture derivatives stay well defined.
    float4 texel = sampleTexels(input.texCoord);
    clipViewport(input.position.xy, input.mask);
    return input.color * texel;
}

// A rendered texture already includes coverage. Only the tint's alpha still
// needs to attenuate its color, including any additive light.
[shader("fragment")]
float4 premultipliedMain(Interpolants input) : SV_Target0
{
    float4 tint = float4(input.color.rgb * input.color.a, input.color.a);
    float4 texel = sampleTexels(input.texCoord);
    clipViewport(input.position.xy, input.mask);
    return tint * texel;
}

// Text uses the red channel of a single-channel coverage mask as alpha.
[shader("fragment")]
float4 maskMain(Interpolants input) : SV_Target0
{
    float coverage = sampleTexels(input.texCoord).r;
    clipViewport(input.position.xy, input.mask);
    return input.color * float4(1.0, 1.0, 1.0, coverage);
}
#endif
