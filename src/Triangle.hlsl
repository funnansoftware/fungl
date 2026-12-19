struct Vertex
{
    float4 position;
    float4 color;
};

cbuffer Triangle : register(b0, space1)
{
    Vertex vertices[3];
};

struct Interpolants
{
    float4 position : SV_Position;
    float4 color : COLOR0;
};

Interpolants vertexMain(uint index : SV_VertexID)
{
    Interpolants output;
    output.position = vertices[index].position;
    output.color = vertices[index].color;
    return output;
}

float4 fragmentMain(Interpolants input) : SV_Target0
{
    return input.color;
}
