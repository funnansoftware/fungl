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
    float4 secondary : TEXCOORD6;
    float2 arc : TEXCOORD7;
    float2 witness : TEXCOORD8;
    float4 handles : TEXCOORD9;
};

// Lines store a nonnegative pixel width. Curves reuse the same two triangles
// and keep their parameters independent of any CPU-side position transforms.
static const float ellipseKind = -1.0;
static const float arcKind = -2.0;
static const float strokeKind = -3.0;
static const float bezierKind = -4.0;

float2 quadCorner(uint index)
{
    return float2(index == 1 || index == 2 || index == 4 ? 1.0 : -1.0,
                  index == 2 || index >= 4 ? 1.0 : -1.0);
}

#include "Stroke.slang"

AnalyticInputs projectQuad(Quad quad, uint index, bool pad)
{
    if (quad.style.x == strokeKind || quad.style.x == bezierKind)
    {
        return projectStroke(quad, index, pad);
    }

    float2 center = pixelVector(0.5 * (quad.a + quad.c)) + translation * pixelScale;
    float2 along = pixelVector(0.5 * (quad.b - quad.a));
    float2 across = pixelVector(0.5 * (quad.c - quad.b));
    float pixelWidth = quad.style.x;
    // LineCap values are flat (0), square (1) and round (2).
    bool extended = pixelWidth >= 0.0 && quad.style.y != 0.0;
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

    bool arc = quad.style.x == arcKind;
    bool fixedWidth = arc && quad.dimensions.y < 0.0;
    float extent = fixedWidth ? quad.dimensions.x : quad.arc.x;

    if (fixedWidth)
    {
        along *= extent / quad.arc.x;
        across *= extent / quad.arc.x;
    }

    float determinant = along.x * across.y - along.y * across.x;
    float4 inverse = float4(across.y, -across.x, -along.y, along.x) / (determinant != 0.0 ? determinant : 1.0);

    // The interpolants still describe the unpadded edges.
    float2 padding = pad ? coveragePadding * (abs(inverse.xz) + abs(inverse.yw)) : float2(0.0);

    if (fixedWidth)
    {
        // Bound the projected centerline plus the physical stroke. The far
        // corner of a square cap is sqrt(2) half-widths from its endpoint.
        float reach = -quad.dimensions.y * (quad.style.y == 1.0 ? sqrt(2.0) : 1.0);
        padding += reach * float2(length(inverse.xy), length(inverse.zw));
    }

    float2 p = quadCorner(index) * (1.0 + padding);
    float2 pixel = center + p.x * along + p.y * across;
    AnalyticInputs output;
    output.position = clipPosition(pixel / pixelScale);
    output.color = determinant != 0.0 ? quad.color : float4(0.0);
    output.center = center;
    output.basis = arc ? inverse * extent : inverse;
    output.style = pixelWidth < 0.0 ? quad.style : float2(0.0, rounded ? fraction : 0.0);
    output.dimensions = quad.dimensions;
    output.secondary = determinant != 0.0 ? quad.secondary : float4(0.0);
    output.ends = quad.arc;
    output.last = float2(0.0);
    output.handles = float4(0.0);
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

float2 pixelGradient(float2 direction, float4 basis)
{
    return direction.x * basis.xy + direction.y * basis.zw;
}

// Return the closest boundary point on the unit circle before scaling by
// the radii. An inward offset follows the ellipse normal, not a radial ray.
float2 ellipseFoot(float2 p, float2 radii)
{
    bool swapAxes = radii.y > radii.x;
    float2 r = swapAxes ? radii.yx : radii;
    float2 point = abs(swapAxes ? p.yx : p);
    float ratio = r.y / r.x;
    float gap = 1.0 - ratio * ratio;
    float2 numerator = point * float2(1.0, ratio * ratio);
    float2 foot;

    if (numerator.y == 0.0)
    {
        // The two nearest normals can meet before the major-axis tip.
        float x = min(numerator.x / gap, 1.0);
        foot = float2(x, sqrt(1.0 - x * x));
    }
    else
    {
        // The displacement to the boundary is parallel to its normal.
        // Solve |numerator / (t + gap, t)| = 1 from a lower bound on t.
        float t = max(numerator.x - gap, numerator.y);

        for (int i = 0; i < 6; ++i)
        {
            float2 scale = rcp(float2(t + gap, t));
            float2 v = numerator * scale;
            t += 0.5 * (dot(v, v) - 1.0) / dot(v * v, scale);
        }

        foot = numerator / float2(t + gap, t);
    }

    return (swapAxes ? foot.yx : foot) * float2(p.x < 0.0 ? -1.0 : 1.0, p.y < 0.0 ? -1.0 : 1.0);
}

float4 smoothEllipse(AnalyticInputs input, float2 p)
{
    float2 radii = input.dimensions;
    float width = input.style.y;
    float offset = length(p);
    float2 radial = offset > 0.0 ? p / offset : float2(1.0, 0.0);
    float2 gradient = pixelGradient(radial, input.basis);
    float bounds = strip(p.x, input.basis.xy) * strip(p.y, input.basis.zw);
    float outer = saturate(min(bounds, strip(offset, gradient)));

    if (width == 0.0 || outer == 0.0)
    {
        return float4(input.color.rgb, input.color.a * outer);
    }

    float2 foot = radii.x == radii.y ? radial : ellipseFoot(p, radii);
    float2 normal = normalize(foot / radii);
    float2 axis = normal * radii;
    float extent = dot(foot, axis) - width;
    float inner = extent > 0.0 ? strip(dot(p, axis) / extent, pixelGradient(axis, input.basis) / extent) : 0.0;

    // The fill and outline partition the covered area. Blend the two
    // disjoint contributions once, including at translucent shared edges.
    float fill = clamp(inner, 0.0, outer);
    float2 weights = float2(fill * input.color.a, (outer - fill) * input.secondary.a);
    float alpha = weights.x + weights.y;
    float3 rgb = input.color.rgb * weights.x + input.secondary.rgb * weights.y;
    return float4(rgb / max(alpha, 1e-20), alpha);
}

float edgeArea(float inside, float2 gradient, bool pad)
{
    return pad ? halfPlane(inside, gradient) : (inside >= 0.0 ? 1.0 : 0.0);
}

float strokeArea(float offset, float width, float2 gradient, bool pad)
{
    return saturate(edgeArea(width - offset, gradient, pad) + edgeArea(width + offset, gradient, pad) - 1.0);
}

// x is the fraction past this angular cut into the arc, y is the cap
// extension. Positive winding is clockwise in the local coordinate system.
float2 arcEnd(AnalyticInputs input, float2 p, float2 ray, float winding, bool pad)
{
    float2 normal = ray;
    float2 tangent = winding * float2(-ray.y, ray.x);
    float2 delta = p - input.dimensions.x * ray;
    float2 across = pixelGradient(normal, input.basis);
    float2 along = pixelGradient(tangent, input.basis);
    float width = abs(input.dimensions.y);

    if (input.dimensions.y < 0.0)
    {
        // A projected tangent can cross the far side of a stretched ring.
        // Use the angular cut there. Only pixels within the cap's width
        // can meet the perpendicular end of the projected stroke.
        float reach = width * length(across) + (pad ? 0.5 * (abs(across.x) + abs(across.y)) : 0.0);

        if (abs(dot(delta, normal)) > reach)
        {
            return float2(edgeArea(dot(delta, tangent), along, pad), 0.0);
        }

        // In target pixels a cap is perpendicular to the projected tangent.
        float4 b = input.basis;
        float det = b.x * b.w - b.y * b.z;
        delta = (delta.x * float2(b.w, -b.z) + delta.y * float2(-b.y, b.x)) / det;
        normal = normalize(across);
        tangent = winding * sign(det) * float2(-normal.y, normal.x);
        across = normal;
        along = tangent;
    }

    float distance = dot(delta, tangent);
    float cut = edgeArea(distance, along, pad);
    float cap = 0.0;

    if (input.style.y == 1.0)
    {
        float end = edgeArea(distance + width, along, pad);
        cap = (end - cut) * strokeArea(dot(delta, normal), width, across, pad);
    }
    else if (input.style.y == 2.0)
    {
        float d = length(delta);
        float2 gradient = d > 0.0 ? (dot(delta, normal) * across + distance * along) / d : across;
        cap = strokeArea(d, width, gradient, pad);
    }

    return float2(cut, cap);
}

float arcArea(AnalyticInputs input, float2 p, bool pad)
{
    float d = length(p);
    float2 gradient = d > 0.0 ? pixelGradient(p / d, input.basis) : input.basis.xy;
    float width = input.dimensions.y;
    width = width < 0.0 ? -width * length(gradient) : width;
    float radius = input.dimensions.x;
    float band = width >= radius ? edgeArea(radius + width - d, gradient, pad) : strokeArea(d - radius, width, gradient, pad);

    float sweep = input.ends.y;

    if (sweep >= 360.0 || (band == 0.0 && input.style.y == 0.0))
    {
        return band;
    }

    float2 start = arcEnd(input, p, input.secondary.xy, 1.0, pad);
    float2 end = arcEnd(input, p, input.secondary.zw, -1.0, pad);
    // Near zero or a full turn both cuts can cross the same pixel.
    float angle = sweep <= 180.0 ? min(start.x, end.x) : max(start.x, end.x);

    if (sweep < 90.0 || sweep > 270.0)
    {
        angle = saturate(start.x + end.x - (sweep < 90.0 ? 1.0 : 0.0));
    }

    float body = band * angle;
    return input.style.y == 2.0 ? max(body, max(start.y, end.y)) : saturate(body + start.y + end.y);
}

[shader("fragment")]
float4 smoothMain(AnalyticInputs input) : SV_Target0
{
    if (input.style.x == strokeKind || input.style.x == bezierKind)
    {
        return float4(input.color.rgb, input.color.a * strokeCoverage(input, true));
    }

    float2 p = shapePoint(input);

    if (input.style.x == ellipseKind)
    {
        return smoothEllipse(input, p);
    }

    if (input.style.x == arcKind)
    {
        return float4(input.color.rgb, input.color.a * arcArea(input, p, true));
    }

    float2 dx = input.basis.xy;
    float2 dy = input.basis.zw;
    float radius = input.style.y;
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
    if (input.style.x == strokeKind || input.style.x == bezierKind)
    {
        return float4(input.color.rgb, input.color.a * strokeCoverage(input, false));
    }

    float2 p = shapePoint(input);

    if (input.style.x == arcKind)
    {
        return float4(input.color.rgb, input.color.a * arcArea(input, p, false));
    }

    float radius = input.style.y;
    float end = abs(p.x) - (1.0 - radius);

    if (radius > 0.0 && end > 0.0 && end * end + radius * radius * p.y * p.y > radius * radius)
    {
        return float4(0.0);
    }

    return input.color;
}
