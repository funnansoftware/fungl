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

float2 tangentFrame(float2 v, float2 tangent)
{
    float2 normal = float2(-tangent.y, tangent.x);
    return float2(dot(v, tangent), dot(v, normal));
}

float2 directionOf(float2 v)
{
    float extent = length(v);
    return extent > 0.0 ? v / extent : float2(0.0);
}

// A control coincident with its endpoint gives a zero first derivative.
// The direction towards the next distinct control is the limiting tangent.
float4 bezierTangents(float4 handles, float chord)
{
    float2 finish = float2(chord, 0.0);
    float2 a = all(handles.xy == 0.0) ? finish + handles.zw : handles.xy;
    float2 b = all(handles.zw == 0.0) ? finish - handles.xy : -handles.zw;
    return float4(directionOf(a), directionOf(b));
}

AnalyticInputs projectStroke(Quad quad, uint index, bool pad)
{
    // A and B are exact shared endpoints. C is a non-collinear corner
    // of the bounds. Its original coordinates in the segment frame let
    // us recover both transformed axes after an arbitrary CPU transform.
    float2 along = pixelVector(quad.b - quad.a) / quad.dimensions.x;
    float2 across = (pixelVector(quad.c - quad.a) - quad.witness.x * along) / quad.witness.y;
    float4 rays = quad.secondary;
    bool curved = quad.style.x == bezierKind;
    float4 handles = quad.handles;
    float chord = quad.dimensions.x;

    if (quad.dimensions.y < 0.0)
    {
        // Fixed-width strokes join in pixel space. Re-evaluate the angle
        // here because a shear or a nonuniform scale can change the join.
        float extent = length(along);
        float2 tangent = extent > 0.0 ? along / extent : float2(0.0);
        float2 x = tangentFrame(along, tangent);
        float2 y = tangentFrame(across, tangent);
        rays = float4(directionOf(rays.x * x + rays.y * y), directionOf(rays.z * x + rays.w * y));
        handles = float4(handles.x * x + handles.y * y, handles.z * x + handles.w * y);
        chord *= extent;
        along = tangent;
        across = float2(-tangent.y, tangent.x);
    }

    if (curved)
    {
        // Measure each join about the endpoint tangent, not the chord.
        float4 tangents = bezierTangents(handles, chord);
        rays = float4(tangentFrame(rays.xy, tangents.xy), tangentFrame(rays.zw, tangents.zw));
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
    float2 pixel;

    if (curved)
    {
        // The convex hull contains the entire curve. Allow the rotated
        // endpoint caps and miters to extend past it in either direction.
        float2 finish = float2(chord, 0.0);
        float2 lo = min(min(handles.xy, finish + handles.zw), min(float2(-start.extension), finish - end.extension));
        float2 hi = max(max(handles.xy, finish + handles.zw), max(float2(start.extension), finish + end.extension));
        lo -= width + padding;
        hi += width + padding;
        float2 p = float2(corner.x < 0.0 ? lo.x : hi.x, corner.y < 0.0 ? lo.y : hi.y);
        pixel = first + p.x * along + p.y * across;
    }
    else
    {
        pixel = corner.x < 0.0 ? first - (start.extension + padding.x) * along : last + (end.extension + padding.x) * along;
        pixel += corner.y * (width + padding.y) * across;
    }

    AnalyticInputs output;
    output.position = clipPosition(pixel / pixelScale);
    output.color = det != 0.0 ? quad.color : float4(0.0);
    output.center = first;
    output.last = last;
    output.basis = inverse;
    output.style = quad.style;
    output.dimensions = float2(chord, quad.dimensions.y);
    output.secondary = float4(start.split, end.split);
    output.ends = float2(start.kind, end.kind);
    output.handles = handles;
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

// Project the pixel onto this cubic span. Split spans have a regular
// derivative, so start at the chord projection and refine the normal
// condition (B(t) - p) . B'(t) = 0 with a bounded Newton iteration.
float bezierBand(AnalyticInputs input, float2 p, float4 tangents, float width, bool pad)
{
    float chord = input.dimensions.x;
    float2 finish = float2(chord, 0.0);
    float2 first = input.handles.xy;
    float2 last = input.handles.zw;
    float2 a = 3.0 * first;
    float2 b = 3.0 * (finish + last - 2.0 * first);
    float2 c = 3.0 * (first - last) - 2.0 * finish;
    float t = saturate(p.x / max(chord, 1e-20));

    // Invert the quadratic speed profile at a stationary endpoint.
    if (all(first == 0.0))
    {
        t = sqrt(t);
    }
    else if (all(last == 0.0))
    {
        t = 1.0 - sqrt(1.0 - t);
    }

    for (int i = 0; i < 4; ++i)
    {
        float2 delta = t * (a + t * (b + t * c)) - p;
        float2 velocity = a + t * (2.0 * b + 3.0 * t * c);
        float2 acceleration = 2.0 * b + 6.0 * t * c;
        float speed2 = dot(velocity, velocity);
        float slope = speed2 + dot(delta, acceleration);
        t = saturate(t - dot(delta, velocity) / max(slope > 0.0 ? slope : speed2, 1e-20));
    }

    float2 offset = p - t * (a + t * (b + t * c));
    float2 tangent = t == 0.0 ? tangents.xy : (t == 1.0 ? tangents.zw : directionOf(a + t * (2.0 * b + 3.0 * t * c)));
    float2 normal = float2(-tangent.y, tangent.x);
    return strokeArea(dot(offset, normal), width, pixelGradient(normal, input.basis), pad);
}

float4 tangentBasis(float4 basis, float2 tangent)
{
    return float4(pixelGradient(tangent, basis), pixelGradient(float2(-tangent.y, tangent.x), basis));
}

float strokeCoverage(AnalyticInputs input, bool pad)
{
    float width = abs(input.dimensions.y);
    float4 basis = input.basis;
    float2 p = shapePoint(input);
    float2 q = input.position.xy - input.last;
    float2 last = float2(dot(q, basis.xy), dot(q, basis.zw));
    float4 lastBasis = basis;
    float band;

    if (input.style.x == bezierKind)
    {
        float4 tangents = bezierTangents(input.handles, input.dimensions.x);
        band = bezierBand(input, p, tangents, width, pad);
        p = tangentFrame(p, tangents.xy);
        last = tangentFrame(last, tangents.zw);
        basis = tangentBasis(input.basis, tangents.xy);
        lastBasis = tangentBasis(input.basis, tangents.zw);
    }
    else
    {
        band = strokeArea(p.y, width, basis.zw, pad);
    }

    float2 a = endCoverage(p, basis, input.secondary.xy, input.ends.x, width, true, pad);
    float2 b = endCoverage(float2(-last.x, last.y), float4(-lastBasis.xy, lastBasis.zw), input.secondary.zw, input.ends.y, width, false, pad);
    return min(band, min(a.y, b.y)) * saturate(a.x + b.x - 1.0);
}
