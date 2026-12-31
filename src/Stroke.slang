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

AnalyticInputs projectStroke(Quad quad, uint index, bool pad)
{
    // A and B are exact shared endpoints. C is a non-collinear corner
    // of the bounds. Its original coordinates in the segment frame let
    // us recover both transformed axes after an arbitrary CPU transform.
    float2 along = pixelVector(quad.b - quad.a) / quad.dimensions.x;
    float2 across = (pixelVector(quad.c - quad.a) - quad.witness.x * along) / quad.witness.y;
    // Invert the original projected frame before a fixed width replaces it
    // with orthogonal pixel axes. Rotate from the chord back into path space.
    float determinant = along.x * across.y - along.y * across.x;
    float4 local = float4(across.y, -across.x, -along.y, along.x) / (determinant != 0.0 ? determinant : 1.0);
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
    output.path = float3(quad.witness.zw, pad ? 1.0 : 0.0);
    output.localBasis = quad.axis.x * local + quad.axis.y * float4(-local.zw, local.xy);
    output.mask = viewportMask;
    return output;
}
