// Each segment owns its part of both joins. A split points inwards from
// the angle bisector in the segment's frame, with +x towards its interior.
// Negative kinds denote open caps, nonnegative kinds match LineJoin.
static const float flatEnd = -1.0;
static const float squareEnd = -2.0;
static const float roundEnd = -3.0;
static const float miterJoin = 0.0;
static const float bevelJoin = 1.0;
static const float roundJoin = 2.0;

struct StrokeEnd
{
    float2 split;
    float kind;
    float extension;
};

StrokeEnd strokeEnd(float2 neighbor, Quad quad)
{
    StrokeEnd result;
    float width = abs(quad.dimensions.y);
    result.split = float2(0.0);

    if (neighbor.y == 0.0 && neighbor.x >= 0.0)
    {
        // A missing neighbor is an open end. A path that doubles back
        // exactly has no bisector, but can still have a round outside.
        result.kind = neighbor.x == 0.0 ? flatEnd - quad.arc.x : (quad.style.y == roundJoin ? roundEnd : flatEnd);
        result.extension = result.kind == flatEnd ? 0.0 : width;
        return result;
    }

    // Difference of the two unit rays, using the perpendicular to
    // their sum near a hairpin to avoid subtracting almost equal values.
    result.split = neighbor.x > 0.0 ? normalize(float2(abs(neighbor.y), -sign(neighbor.y) * (1.0 + neighbor.x)))
                                    : normalize(float2(1.0 - neighbor.x, -neighbor.y));
    result.kind = quad.style.y;

    // The miter length in half-widths is 1 / sin(angle / 2).
    if (result.kind == miterJoin && result.split.x * quad.arc.y < 1.0)
    {
        result.kind = bevelJoin;
    }

    // Even collinear pieces must both rasterize centers on the seam. The
    // ownership test below decides which one shades them in either direction.
    result.extension = result.kind == miterJoin ? width * max(1.0, abs(result.split.y) / result.split.x) : width;
    return result;
}

float2 projectedRay(float2 ray, float2 along, float2 across, float2 tangent)
{
    float2 v = ray.x * along + ray.y * across;
    float extent = length(v);
    float2 normal = float2(-tangent.y, tangent.x);
    return extent > 0.0 ? float2(dot(v, tangent), dot(v, normal)) / extent : float2(0.0);
}

AnalyticInputs projectStroke(Quad quad, uint index, bool pad)
{
    // A and B are exact shared endpoints. C is a non-collinear corner
    // of the bounds. Its original coordinates in the segment frame let
    // us recover both transformed axes after an arbitrary CPU transform.
    float2 along = pixelVector(quad.b - quad.a) / quad.dimensions.x;
    float2 across = (pixelVector(quad.c - quad.a) - quad.witness.x * along) / quad.witness.y;
    float4 rays = quad.secondary;

    if (quad.dimensions.y < 0.0)
    {
        // Fixed-width strokes join in pixel space. Re-evaluate the angle
        // here because a shear or a nonuniform scale can change the join.
        float extent = length(along);
        float2 tangent = extent > 0.0 ? along / extent : float2(0.0);
        rays = float4(projectedRay(rays.xy, along, across, tangent), projectedRay(rays.zw, along, across, tangent));
        along = tangent;
        across = float2(-tangent.y, tangent.x);
    }

    StrokeEnd start = strokeEnd(rays.xy, quad);
    StrokeEnd end = strokeEnd(float2(-rays.z, rays.w), quad);
    float det = along.x * across.y - along.y * across.x;
    float4 inverse = float4(across.y, -across.x, -along.y, along.x) / (det != 0.0 ? det : 1.0);
    float2 padding = pad ? coveragePadding * (abs(inverse.xz) + abs(inverse.yw)) : float2(0.0);
    float2 corner = quadCorner(index);
    float width = abs(quad.dimensions.y);
    float2 first = pixelVector(quad.a) + translation * pixelScale;
    float2 last = pixelVector(quad.b) + translation * pixelScale;
    float2 pixel = corner.x < 0.0 ? first - (start.extension + padding.x) * along : last + (end.extension + padding.x) * along;
    pixel += corner.y * (width + padding.y) * across;

    AnalyticInputs output;
    output.position = clipPosition(pixel / pixelScale);
    output.color = det != 0.0 ? quad.color : float4(0.0);
    output.center = first;
    output.last = last;
    output.basis = inverse;
    output.style = quad.style;
    output.dimensions = quad.dimensions;
    output.secondary = float4(start.split, end.split);
    output.ends = float2(start.kind, end.kind);
    return output;
}

// x clips the length of the strip. y bounds its coverage at a curved or
// beveled edge, where the edge and strip can cut the same part of a pixel.
float2 endCoverage(float2 p, float4 basis, float2 split, float kind, float width, bool first, bool pad)
{
    if (kind == flatEnd || kind == squareEnd)
    {
        return float2(edgeArea(p.x + (kind == squareEnd ? width : 0.0), basis.xy, pad), 1.0);
    }

    if (kind >= 0.0)
    {
        // Only exterior edges get filtered. Use complementary half-planes
        // at the internal seam so even a translucent stroke blends once.
        // Bias exact ties toward the outgoing segment by 1/1024 pixel.
        float bias = length(pixelGradient(split, basis)) / 1024.0;

        if (dot(p, split) < (first ? -bias : bias))
        {
            return float2(0.0);
        }

        if (kind == bevelJoin && split.y != 0.0)
        {
            float2 inward = float2(abs(split.y), -sign(split.y) * split.x);
            return float2(1.0, edgeArea(dot(p, inward) + width * split.x, pixelGradient(inward, basis), pad));
        }
    }

    if ((kind == roundEnd || kind == roundJoin) && p.x < 0.0)
    {
        float d = length(p);
        return float2(1.0, strokeArea(d, width, pixelGradient(p / d, basis), pad));
    }

    return float2(1.0);
}

float strokeCoverage(AnalyticInputs input, bool pad)
{
    float width = abs(input.dimensions.y);
    float4 basis = input.basis;
    float2 p = shapePoint(input);
    float2 q = input.position.xy - input.last;
    float2 last = float2(-dot(q, basis.xy), dot(q, basis.zw));
    float band = strokeArea(p.y, width, basis.zw, pad);
    float2 a = endCoverage(p, basis, input.secondary.xy, input.ends.x, width, true, pad);
    float2 b = endCoverage(last, float4(-basis.xy, basis.zw), input.secondary.zw, input.ends.y, width, false, pad);
    return min(band, min(a.y, b.y)) * saturate(a.x + b.x - 1.0);
}
