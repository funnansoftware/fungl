struct Interpolants
{
    float4 position : SV_Position;
    float4 color : COLOR0;
    float2 texCoord : TEXCOORD0;
};

// Fraction of a square pixel on the inside of a straight edge. At each corner
// the area grows quadratically, then linearly between the two inner corners.
float halfPlane(float inside, float2 normal)
{
    float major = max(abs(normal.x), abs(normal.y));
    float minor = max(min(abs(normal.x), abs(normal.y)), 0.000001);
    float reach = max(0.5 * (major + minor) - abs(inside), 0.0);
    float corner = min(reach, minor);
    float area = (max(reach - minor, 0.0) + 0.5 * corner * corner / minor) / major;
    return inside > 0.0 ? 1.0 - area : area;
}

[shader("fragment")]
float4 fragmentMain(Interpolants input) : SV_Target0
{
    // Lines run from -1 to +1 along x. Rings have unit radius. The gradient
    // recovers the half length or radius in pixels without a per-shape uniform.
    float2 point = input.texCoord;
    float2 gradient = float2(ddx(point.x), ddy(point.x));
    float scale = rcp(length(gradient));
    float halfWidth = 0.5 * abs(input.color.a);
    float2 normal = gradient * scale;
    float offset = point.y;
    float cap = 1.0;

    if (input.color.a < 0.0)
    {
        // Approximate the two curved edges with their local tangents.
        float radius = length(point);
        normal = radius > 0.0 ? point / radius : float2(1.0, 0.0);
        offset = (radius - 1.0) * scale;
    }
    else
    {
        // A quarter turn swaps the projected pixel sides, preserving the area.
        cap = halfPlane((1.0 - abs(point.x)) * scale, normal);
    }

    float coverage = halfPlane(halfWidth - offset, normal) + halfPlane(halfWidth + offset, normal) - 1.0;
    return float4(input.color.rgb, saturate(coverage * cap));
}
