struct Vertex
{
    float4 position;
    float4 color;
};

// SDL_GPU vertex uniform slot 0 is in descriptor set 1.
[[vk::binding(0, 1)]]
cbuffer Triangle : register(b0, space1)
{
    Vertex vertices[3];
};

struct Interpolants
{
    float4 position : SV_Position;
    float4 color : COLOR0;
};

#ifdef FUNGL_VULKAN
// Use VertexIndex directly. SDL draws from vertex zero and does not require shaderDrawParameters.
#define VERTEX_ID SV_VulkanVertexID
#else
#define VERTEX_ID SV_VertexID
#endif

[shader("vertex")]
Interpolants vertexMain(uint index : VERTEX_ID)
{
    Interpolants output;
    output.position = vertices[index].position;
    output.color = vertices[index].color;
    return output;
}

[shader("fragment")]
float4 fragmentMain(Interpolants input) : SV_Target0
{
    return input.color;
}
