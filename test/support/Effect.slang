// The application's only parameter is a straight-alpha RGBA multiplier.
[[vk::binding(0, 3)]]
cbuffer Parameters : register(b0, space3)
{
    float4 tint;
};

struct Interpolants
{
    float4 position : SV_Position;
    float4 color : COLOR0;
    float2 texCoord : TEXCOORD0;
};

[shader("fragment")]
float4 fragmentMain(Interpolants input) : SV_Target0
{
    return tint * input.color;
}

#ifdef SEPARATE_SAMPLER
Texture2D sourceTexture : register(t0, space2);
SamplerState sourceSampler : register(s0, space2);
#else
[[vk::binding(0, 2)]]
Sampler2D sourceTexture;
#endif

float4 sampleTexels(float2 texCoord)
{
    uint width;
    uint height;
    sourceTexture.GetDimensions(width, height);
    const float2 uv = texCoord / float2(width, height);
#ifdef SEPARATE_SAMPLER
    return sourceTexture.Sample(sourceSampler, uv);
#else
    return sourceTexture.Sample(uv);
#endif
}

[shader("fragment")]
float4 texturedMain(Interpolants input) : SV_Target0
{
    return tint * input.color * sampleTexels(input.texCoord);
}

[shader("fragment")]
float4 mirrorMain(Interpolants input) : SV_Target0
{
    uint width;
    uint height;
    sourceTexture.GetDimensions(width, height);
    return tint * input.color * sampleTexels(float2(width - input.texCoord.x, input.texCoord.y));
}

[shader("fragment")]
float4 maskMain(Interpolants input) : SV_Target0
{
    return tint * input.color * float4(1.0, 1.0, 1.0, sampleTexels(input.texCoord).r);
}
