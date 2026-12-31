struct Edge
{
    float2 start;
    float2 first;
    float2 second;
    float2 end;
};

Edge loadEdge(uint index)
{
    PathRecord record = loadRecord(index);
    Edge edge;
    edge.start = record.first.xy;
    edge.first = record.first.zw;
    edge.second = record.second.xy;
    edge.end = record.second.zw;
    return edge;
}

float2 evaluate(Edge edge, float t)
{
    float u = 1.0 - t;
    return (u * edge.start + 3.0 * t * edge.first) * (u * u)
         + (t * edge.end + 3.0 * u * edge.second) * (t * t);
}

// The CPU splits at extrema of both x and y. Invert only a single
// monotone interval, even at a cusp or a horizontal tangent.
float crossing(Edge edge, float y)
{
    if (all(edge.start == edge.first) && all(edge.second == edge.end))
    {
        return lerp(edge.start.x, edge.end.x, (y - edge.start.y) / (edge.end.y - edge.start.y));
    }

    bool ascending = edge.start.y < edge.end.y;
    float low = 0.0;
    float high = 1.0;

    for (int i = 0; i < 20; ++i)
    {
        float t = 0.5 * (low + high);
        bool before = (evaluate(edge, t).y < y) == ascending;
        low = before ? t : low;
        high = before ? high : t;
    }

    return evaluate(edge, 0.5 * (low + high)).x;
}

// A ray to the right counts the lower y endpoint and skips the higher
// one. Adjacent edges then agree at a shared vertex on the scanline.
int winding(Edge edge, float2 p)
{
    float2 low = min(edge.start, edge.end);
    float2 high = max(edge.start, edge.end);

    if (p.y < low.y || p.y >= high.y || p.x >= high.x)
    {
        return 0;
    }

    if (p.x >= low.x && p.x >= crossing(edge, p.y))
    {
        return 0;
    }

    return edge.start.y < edge.end.y ? 1 : -1;
}

bool touchesPixel(Edge edge, float2 p, float2 radius)
{
    float2 low = min(edge.start, edge.end);
    float2 high = max(edge.start, edge.end);

    if (any(p + radius < low) || any(p - radius > high))
    {
        return false;
    }

    if (low.y == high.y || low.x == high.x)
    {
        return true;
    }

    // Clip to the pixel's y interval before testing x. This avoids
    // supersampling the entire bounding box of a long diagonal.
    float x0 = crossing(edge, max(p.y - radius.y, low.y));
    float x1 = crossing(edge, min(p.y + radius.y, high.y));
    return p.x + radius.x >= min(x0, x1) && p.x - radius.x <= max(x0, x1);
}

bool inside(int count, bool evenOdd)
{
    return evenOdd ? (count & 1) != 0 : count != 0;
}

float fillCoverage(AnalyticInputs input)
{
    float2 p = shapePoint(input);
    float2 radius = 0.5 * (abs(input.basis.xz) + abs(input.basis.yw));
    bool smooth = input.path.z != 0.0;
    bool evenOdd = input.style.y != 0.0;
    uint count = uint(input.dimensions.x);
    bool boundary = false;
    int center = 0;

    for (uint i = 0; i < count; ++i)
    {
        Edge edge = loadEdge(i);

        if (smooth && touchesPixel(edge, p, radius))
        {
            boundary = true;
            break;
        }

        center += winding(edge, p);
    }

    if (!boundary)
    {
        return inside(center, evenOdd) ? 1.0 : 0.0;
    }

    // Stratify the physical pixel into 8x8 cells, with one sample in each
    // of 64 rows and columns. Mirror pairs about the center and avoid both
    // diagonals. Resolve winding per sample before blending the color once.
    // Pack one offset per nibble, starting with the low nibble. This keeps
    // both permutations in registers without dynamically indexed arrays.
    static const uint xOffsets = 0x72143650u;
    static const uint yOffsets = 0x06352417u;
    int covered = 0;

    for (uint j = 0; j < 64; ++j)
    {
        uint x = j % 8;
        uint y = j / 8;
        uint dx = (xOffsets >> (4 * y)) & 7;
        uint dy = (yOffsets >> (4 * x)) & 7;
        float2 offset = (float2(8 * x + dx, 8 * y + dy) - 31.5) / 64.0;
        float2 tap = p + input.basis.xz * offset.x + input.basis.yw * offset.y;
        int total = 0;

        for (uint i = 0; i < count; ++i)
        {
            total += winding(loadEdge(i), tap);
        }

        covered += inside(total, evenOdd) ? 1 : 0;
    }

    return float(covered) / 64.0;
}
