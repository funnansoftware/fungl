// SDL_GPU vertex uniform slot 0 is in descriptor set 1.
[[vk::binding(0, 1)]]
cbuffer WindowTransform : register(b0, space1)
{
    float4 scaleAndOffset;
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
    output.position = float4(position * scaleAndOffset.xy + scaleAndOffset.zw, 0.0, 1.0);
    output.color = color;
    output.texCoord = texCoord;
    return output;
}

[shader("fragment")]
float4 fragmentMain(Interpolants input) : SV_Target0
{
    return input.color;
}

// SDL_GPU binds the texture and sampler together on Vulkan and separately on WebGPU.
[[vk::binding(0, 2)]]
Sampler2D sourceTexture : register(t0, space2) : register(s0, space2);

[[vk::binding(0, 3)]]
cbuffer TextureInfo : register(b0, space3)
{
    float4 inverseSizeAndMask;
};

[shader("fragment")]
float4 texturedMain(Interpolants input) : SV_Target0
{
    float4 texel = sourceTexture.Sample(input.texCoord * inverseSizeAndMask.xy);
    // Text uses the red channel of a single-channel coverage mask as alpha.
    return input.color * (inverseSizeAndMask.z > 0.0 ? float4(1.0, 1.0, 1.0, texel.r) : texel);
}
