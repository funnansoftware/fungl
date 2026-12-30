// Each instance reads the first three corners of an ordinary six-vertex quad.
// The inverse basis maps a pixel back into the unpadded [-1, 1] shape.
struct AnalyticInputs
{
    float4 position : SV_Position;
    nointerpolation float4 color : COLOR0;
    nointerpolation float2 center : TEXCOORD0;
    nointerpolation float4 basis : TEXCOORD1;
    nointerpolation float capRadius : TEXCOORD2;
};

float2 pixelVector(float2 v)
{
    return (v * linear.xw + v.yx * linear.yz) * pixelScale;
}

struct Quad
{
    float2 a : TEXCOORD0;
    float2 b : TEXCOORD1;
    float2 c : TEXCOORD2;
    float4 color : TEXCOORD3;
    float2 style : TEXCOORD4;
    float2 dimensions : TEXCOORD5;
};

AnalyticInputs projectQuad(Quad quad, uint index, bool pad)
{
    float2 center = pixelVector(0.5 * (quad.a + quad.c)) + translation * pixelScale;
    float2 along = pixelVector(0.5 * (quad.b - quad.a));
    float2 across = pixelVector(0.5 * (quad.c - quad.b));
    float pixelWidth = quad.style.x;
    // LineCap values are flat (0), square (1) and round (2).
    bool extended = quad.style.y != 0.0;
    bool rounded = quad.style.y == 2.0;
    float fraction = extended ? quad.dimensions.y / (quad.dimensions.x + quad.dimensions.y) : 0.0;

    if (pixelWidth > 0.0)
    {
        // Recover the projected centerline before building caps in target pixels.
        float extent = length(along);
        float2 direction = extent > 0.0 ? along / extent : float2(0.0);
        float radius = pixelWidth * 0.5;
        extent = extended ? extent * (1.0 - fraction) + radius : extent;
        along = direction * extent;
        across = float2(-direction.y, direction.x) * radius;
        fraction = extended ? radius / extent : 0.0;
    }

    float determinant = along.x * across.y - along.y * across.x;
    float4 inverse = float4(across.y, -across.x, -along.y, along.x) / (determinant != 0.0 ? determinant : 1.0);

    // The interpolants still describe the unpadded edges.
    float2 padding = pad ? coveragePadding * (abs(inverse.xz) + abs(inverse.yw)) : float2(0.0);
    float2 corner = float2(index == 1 || index == 2 || index == 4 ? 1.0 : -1.0,
                           index == 2 || index >= 4 ? 1.0 : -1.0);
    float2 p = corner * (1.0 + padding);
    float2 pixel = center + p.x * along + p.y * across;
    AnalyticInputs output;
    output.position = clipPosition(pixel / pixelScale);
    output.color = determinant != 0.0 ? quad.color : float4(0.0);
    output.center = center;
    output.basis = inverse;
    output.capRadius = rounded ? fraction : 0.0;
    return output;
}

[shader("vertex")]
AnalyticInputs smoothVertexMain(Quad quad, uint index : SV_VertexID)
{
    return projectQuad(quad, index, true);
}

[shader("vertex")]
AnalyticInputs hardVertexMain(Quad quad, uint index : SV_VertexID)
{
    // Keep the rasterizer's top-left fill rule for hard edges. Comparing
    // both sides in the fragment shader can light two rows for a 1px stroke.
    return projectQuad(quad, index, false);
}

float2 shapePoint(AnalyticInputs input)
{
    float2 pixel = input.position.xy - input.center;
    return float2(dot(pixel, input.basis.xy), dot(pixel, input.basis.zw));
}

// A pixel cut by a straight edge first loses a triangle, then a trapezoid.
// Both the signed distance and its gradient are in shape coordinates.
float halfPlane(float inside, float2 gradient)
{
    float2 sides = abs(gradient);
    float major = max(sides.x, sides.y);
    float minor = min(sides.x, sides.y);
    float reach = max(0.5 * (major + minor) - abs(inside), 0.0);
    float corner = min(reach, minor);
    float area = (max(reach - minor, 0.0) + 0.5 * corner * corner / max(minor, 1e-20)) / max(major, 1e-20);
    return inside > 0.0 ? 1.0 - area : area;
}

float strip(float offset, float2 gradient)
{
    // Both edges can cut the same pixel on a subpixel stroke.
    return halfPlane(1.0 - offset, gradient) + halfPlane(1.0 + offset, gradient) - 1.0;
}

[shader("fragment")]
float4 smoothMain(AnalyticInputs input) : SV_Target0
{
    float2 p = shapePoint(input);
    float2 dx = input.basis.xy;
    float2 dy = input.basis.zw;
    float radius = input.capRadius;
    float coverage = strip(p.x, dx) * strip(p.y, dy);

    if (radius > 0.0)
    {
        // Extend the straight strip into a capsule in the original metric.
        // At a round end use the tangent of its transformed boundary.
        float2 q = float2(max(abs(p.x) - (1.0 - radius), 0.0) / radius, p.y);
        float distance = length(q);
        float2 gradient = distance > 0.0 ? (q.x * sign(p.x) / radius * dx + q.y * dy) / distance : dy;

        // A tangent at the tip of a flattened cap can miss the narrow
        // sides. The capsule cannot cover more than its bounding rectangle.
        coverage = min(coverage, strip(distance, gradient));
    }

    return float4(input.color.rgb, input.color.a * saturate(coverage));
}

[shader("fragment")]
float4 hardMain(AnalyticInputs input) : SV_Target0
{
    float radius = input.capRadius;
    float2 p = shapePoint(input);
    float end = abs(p.x) - (1.0 - radius);

    if (radius > 0.0 && end > 0.0 && end * end + radius * radius * p.y * p.y > radius * radius)
    {
        return float4(0.0);
    }

    return input.color;
}
