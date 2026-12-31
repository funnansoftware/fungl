static const float strokeKind = -3.0;
static const float bezierKind = -4.0;
static const float fillKind = -5.0;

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

float2 pixelGradient(float2 direction, float4 basis)
{
    return direction.x * basis.xy + direction.y * basis.zw;
}

float edgeArea(float inside, float2 gradient, bool pad)
{
    return pad ? halfPlane(inside, gradient) : (inside >= 0.0 ? 1.0 : 0.0);
}

float strokeArea(float offset, float width, float2 gradient, bool pad)
{
    return saturate(edgeArea(width - offset, gradient, pad) + edgeArea(width + offset, gradient, pad) - 1.0);
}

// Each segment owns its part of both joins. A split points inwards from
// the angle bisector in the segment's frame, with +x towards its interior.
// Negative kinds denote open caps, nonnegative kinds match LineJoin.
static const float flatEnd = -1.0;
static const float squareEnd = -2.0;
static const float roundEnd = -3.0;
static const float miterJoin = 0.0;
static const float bevelJoin = 1.0;
static const float roundJoin = 2.0;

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
