// Each instance reads an ordinary six-vertex quad. Bézier spans also use
// the last corner's color for the two control offsets.
// The inverse basis maps a pixel back into the unpadded [-1, 1] shape,
// or into local distance from the center for a circular arc.
struct AnalyticInputs
{
    float4 position : SV_Position;
    nointerpolation float4 color : COLOR0;
    nointerpolation float2 center : TEXCOORD0;
    nointerpolation float4 basis : TEXCOORD1;
    nointerpolation float2 style : TEXCOORD2;
    nointerpolation float2 dimensions : TEXCOORD3;
    nointerpolation float4 secondary : TEXCOORD4;
    nointerpolation float2 ends : TEXCOORD5;
    nointerpolation float2 last : TEXCOORD6;
    nointerpolation float4 handles : TEXCOORD7;
    // Path paint uses the original local coordinates even for pixel widths.
    nointerpolation float3 path : TEXCOORD8; // local origin, smooth edge flag
    nointerpolation float4 localBasis : TEXCOORD9;
    nointerpolation float4 mask : TEXCOORD10;
};

// The mask stays in target pixels as the camera and geometry move. Its last
// component converts vertical distances to horizontal pixel units.
void clipViewport(float2 pixel, float4 mask)
{
    if (mask.z > 0.0)
    {
        float2 delta = (pixel - mask.xy) * float2(1.0, mask.w);
        if (dot(delta, delta) > mask.z * mask.z)
        {
            discard;
        }
    }
}

float2 shapePoint(AnalyticInputs input)
{
    float2 pixel = input.position.xy - input.center;
    return float2(dot(pixel, input.basis.xy), dot(pixel, input.basis.zw));
}
