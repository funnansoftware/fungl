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
    float2 windowPosition : TEXCOORD0;
};

[shader("vertex")]
Interpolants vertexMain(float2 position : TEXCOORD0, float4 color : TEXCOORD1)
{
    Interpolants output;
    output.position = float4(position * scaleAndOffset.xy + scaleAndOffset.zw, 0.0, 1.0);
    output.color = color;
    output.windowPosition = position;
    return output;
}

[shader("fragment")]
float4 fragmentMain(Interpolants input) : SV_Target0
{
    return input.color;
}

// SDL_GPU binds the mask and sampler together on Vulkan and separately on WebGPU.
[[vk::binding(0, 2)]]
Sampler2D textMask : register(t0, space2) : register(s0, space2);

[[vk::binding(0, 3)]]
cbuffer TextBounds : register(b0, space3)
{
    float4 originAndInverseSize;
};

[shader("fragment")]
float4 textMain(Interpolants input) : SV_Target0
{
    float2 uv = (input.windowPosition - originAndInverseSize.xy) * originAndInverseSize.zw;
    float coverage = textMask.Sample(uv).r;
    return float4(input.color.rgb, input.color.a * coverage);
}
