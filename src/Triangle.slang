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
};

[shader("vertex")]
Interpolants vertexMain(float2 position : TEXCOORD0, float4 color : TEXCOORD1)
{
    Interpolants output;
    output.position = float4(position * scaleAndOffset.xy + scaleAndOffset.zw, 0.0, 1.0);
    output.color = color;
    return output;
}

[shader("fragment")]
float4 fragmentMain(Interpolants input) : SV_Target0
{
    return input.color;
}
