#ifndef PATH_WGSL
#include "AnalyticInputs.slang"
#include "StrokeCoverage.slang"
#endif

// A fill stores one record per edge, then an optional gradient. A gradient
// stroke has no fill edges. Solid strokes use the regular analytic pipeline.
struct PathRecord
{
    float4 first;
    float4 second;
};

#ifdef RAW_PATH_BUFFER
// SDL binds D3D12 storage as a raw SRV without a structure stride.
ByteAddressBuffer records : register(t0, space2);
cbuffer PathLocation : register(b0, space3)
{
    uint byteOffset;
};

PathRecord loadRecord(uint index)
{
    PathRecord record;
    record.first = asfloat(records.Load4(byteOffset + index * 32));
    record.second = asfloat(records.Load4(byteOffset + index * 32 + 16));
    return record;
}
#else
[[vk::binding(0, 2)]]
StructuredBuffer<PathRecord> records : register(t0, space2);

PathRecord loadRecord(uint index)
{
    return records[index];
}
#endif

#include "PathFill.slang"

float4 sampleGradient(uint index, float2 point)
{
    PathRecord header = loadRecord(index);
    float2 delta = (point - header.first.xy) / header.second.x;
    float2 direction = header.first.zw;
    float t = all(direction == 0.0) ? length(delta) : dot(delta, direction);

    // Find the first stop strictly after t. At a repeated offset the last
    // stop wins, and interpolation never divides by a zero-width interval.
    uint first = index + 1;
    uint end = first + uint(header.second.y);
    uint low = first;
    uint high = end;

    while (low < high)
    {
        uint mid = low + (high - low) / 2;

        if (loadRecord(mid).first.x <= t)
        {
            low = mid + 1;
        }
        else
        {
            high = mid;
        }
    }

    if (low == first || low == end)
    {
        return loadRecord(low == first ? first : end - 1).second;
    }

    PathRecord a = loadRecord(low - 1);
    PathRecord b = loadRecord(low);
    return lerp(a.second, b.second, (t - a.first.x) / (b.first.x - a.first.x));
}

[shader("fragment")]
float4 pathMain(AnalyticInputs input) : SV_Target0
{
    clipViewport(input.position.xy, input.mask);
    bool fill = input.style.x == fillKind;
    float coverage;

    if (fill)
    {
        coverage = fillCoverage(input);
    }
    else
    {
        coverage = strokeCoverage(input, input.path.z != 0.0);
    }

    float4 color = input.color;

    if (!fill || input.dimensions.y != 0.0)
    {
        float2 pixel = input.position.xy - input.center;
        float2 local = input.path.xy + float2(dot(pixel, input.localBasis.xy), dot(pixel, input.localBasis.zw));
        float4 paint = sampleGradient(fill ? uint(input.dimensions.x) : 0, local);
        // Stops are premultiplied. The built-in blend state takes straight RGBA.
        color *= float4(paint.rgb / max(paint.a, 1e-20), paint.a);
    }

    return float4(color.rgb, color.a * coverage);
}
