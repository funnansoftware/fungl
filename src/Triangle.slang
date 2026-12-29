// SDL_GPU vertex uniform slot 0 is in descriptor set 1.
[[vk::binding(0, 1)]]
cbuffer WindowTransform : register(b0, space1)
{
    float4 scaleAndOffset;
    float4 linear;
    float4 translation;
};

struct Interpolants
{
    float4 position : SV_Position;
    float4 color : COLOR0;
    float2 texCoord : TEXCOORD0;
};

[shader("vertex")]
Interpolants vertexMain(float2 position : TEXCOORD0, float4 color : TEXCOORD1, float2 texCoord : TEXCOORD2)
{
    Interpolants output;
    float2 mapped = position * linear.xw + position.yx * linear.yz + translation.xy;
    output.position = float4(mapped * scaleAndOffset.xy + scaleAndOffset.zw, 0.0, 1.0);
    output.color = color;
    output.texCoord = texCoord;
    return output;
}

[shader("fragment")]
float4 fragmentMain(Interpolants input) : SV_Target0
{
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

// Read the size from the texture. SDL's WebGPU backend limits how many uniforms a frame can push.
float4 sampleTexels(float2 texCoord)
{
    uint width;
    uint height;
    sourceTexture.GetDimensions(width, height);
    const float2 uv = texCoord * (1.0 / float2(width, height));
#ifdef SEPARATE_SAMPLER
    return sourceTexture.Sample(sourceSampler, uv);
#else
    return sourceTexture.Sample(uv);
#endif
}

[shader("fragment")]
float4 texturedMain(Interpolants input) : SV_Target0
{
    return input.color * sampleTexels(input.texCoord);
}

// A rendered texture already includes coverage. Only the tint's alpha still
// needs to attenuate its color, including any additive light.
[shader("fragment")]
float4 premultipliedMain(Interpolants input) : SV_Target0
{
    float4 tint = float4(input.color.rgb * input.color.a, input.color.a);
    return tint * sampleTexels(input.texCoord);
}

// Text uses the red channel of a single-channel coverage mask as alpha.
[shader("fragment")]
float4 maskMain(Interpolants input) : SV_Target0
{
    return input.color * float4(1.0, 1.0, 1.0, sampleTexels(input.texCoord).r);
}
