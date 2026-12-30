# Anti-aliasing for cockpit instruments

[Smooth lines](#smooth-lines), [circles, ellipses and arcs](../README.md#smooth-circles-ellipses-and-arcs)
now use analytic coverage in the built-in renderer. The original panel
comparison below measured prototype rings. The [curve rendering tests](../test/CurveRendering.test.cpp)
exercise the public shapes separately.

**The analytic prototype gave the best image quality on this panel.**
It produced the smallest image and motion errors at all three sizes on
both tested backends. At 4K, this entire offscreen panel took **32.08 µs
on Direct3D 12 and 29.88 µs on Vulkan** per completed frame. The existing
shape path took 48.26 and 49.09 µs. Those figures include recording and
submitting the strokes. They exclude the game simulation, text and presentation.

The [roadmap](roadmap.md#instrument-rendering-and-layout) calls for checking
Metal and WebGPU before choosing a default. Keep coverage fringes
as a candidate for arbitrary paths, where a closed-form distance may be harder
to compute. A 4× multisampled target is also useful for existing triangle
geometry that has no shape-specific shader.

## Completed frame time

Windows 11 build 26300, AMD Ryzen 9 9950X3D, Radeon RX 9070 XT, MSVC
`windows-release` static build. SDL reported D3D12 driver 32.0.32031.5009
and Vulkan driver 26.12.1 (LLPC). Values are **median microseconds per frame**
over 32 blocks. Lower is better.

| Path | D3D12 1080p | D3D12 1440p | D3D12 4K | Vulkan 1080p | Vulkan 1440p | Vulkan 4K |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Current renderer | 32.70 | 36.09 | 48.26 | 34.29 | 35.11 | 49.09 |
| 4× MSAA | 54.82 | 76.73 | 136.76 | 54.27 | 75.48 | 136.45 |
| 2×2 SSAA | 122.71 | 146.98 | 177.29 | 79.45 | 104.50 | 180.95 |
| Fine rings | 54.65 | 60.25 | 70.12 | 57.62 | 61.33 | 70.67 |
| Fine rings + 4× MSAA | 55.71 | 69.55 | 125.14 | 53.12 | 68.56 | 124.24 |
| Fine rings + 2×2 SSAA | 69.36 | 87.31 | 145.50 | 68.89 | 87.79 | 146.97 |
| Coverage fringe | 110.48 | 120.44 | 141.80 | 103.89 | 113.57 | 129.05 |
| Analytic coverage | 30.81 | 28.70 | 32.08 | 31.57 | 29.54 | 29.88 |

The [measurement summary](instrument-antialiasing.csv) includes the individual
run medians, median absolute deviation (MAD) across block means and quality
metrics for each backend. The stock 2×2 supersampling path varied most on
Direct3D 12 at 1080p and 1440p (MAD 27.23 and 22.96 µs). Small timing
differences, especially between analytic coverage and the stock renderer at
1080p, deserve a repeat on the target machine.

## Image quality and motion

Each cell gives **image RMS error / motion RMS error** in RGB channel units
on a 0–255 scale. Lower is better. The two backends agreed to the precision
shown. This does not imply identical pixels.

| Path | 1920 × 1080 | 2560 × 1440 | 3840 × 2160 |
| --- | ---: | ---: | ---: |
| Current renderer | 47.193 / 36.284 | 45.557 / 37.219 | 47.422 / 37.410 |
| 4× MSAA | 24.610 / 13.100 | 24.695 / 13.027 | 25.454 / 14.505 |
| 2×2 SSAA | 25.481 / 15.071 | 25.426 / 14.687 | 26.058 / 16.052 |
| Fine rings | 41.436 / 35.974 | 39.814 / 36.907 | 40.819 / 36.190 |
| Fine rings + 4× MSAA | 13.795 / 12.525 | 14.124 / 12.242 | 13.679 / 12.078 |
| Fine rings + 2×2 SSAA | 14.084 / 14.503 | 14.443 / 14.026 | 13.857 / 13.599 |
| Coverage fringe | 4.125 / 3.395 | 4.128 / 3.358 | 3.924 / 3.308 |
| Analytic coverage | 1.772 / 1.811 | 2.112 / 1.707 | 1.753 / 1.765 |

Two effects are easy to confuse when looking at a ring.

- **Curve approximation.** The stock [circle mesh](../src/Graphics.ixx)
  uses four times the ceiling of the square root of the outer radius for
  this workload. At 421 pixels that gives 84 sides and about 0.29 pixels of
  inward error halfway along a chord. MSAA smooths those straight edges.
  With finer rings, 4K MSAA image error fell from 25.454 to 13.679.
- **Pixel coverage.** Even with fine rings, a single center sample can turn
  a thin moving line fully on or off. At 4K the fine mesh alone had motion
  error 36.190. A fringe brought that down to 3.308, and analytic coverage
  to 1.765. Inspect the moving sweep, small circles and sloping pitch lines
  when judging stability.

## What the benchmark draws

The [panel](../test/benchmark/aa/Instrument.cpp) has 254 flat-ended segments
and 17 rings. A rotating sweep, moving synthetic tracks and a banked pitch
ladder move relative to a fixed scale and reticle. Positions and radii scale
from a 1920 × 1080 design. Stroke widths stay at one or two **physical pixels**.
All methods draw the same ordered strokes in opaque colors over black, using
[render textures](../README.md#render-targets) with RGBA8 UNORM output.

| Path | Implementation |
| --- | --- |
| Current renderer | Existing `Line` and outlined `Circle`, with the inward outline centered on the intended radius. |
| 4× MSAA | [Four hardware samples](../src/RenderTexture.cpp) per pixel and a render-pass resolve to a normal texture. No fallback if support is missing. |
| 2×2 SSAA | Draw the same triangles at twice the width and height, then sample the centers of 2×2 texel groups with linear filtering in a second pass. Both passes count. |
| Fine controls | Use the same line geometry and about 16 times the square root of the ring radius in segments, with about 0.02 pixels of chord error. Repeat with single sampling, MSAA and SSAA. |
| Coverage fringe | Use that finer angular spacing and interpolate alpha across one-pixel bands on both sides of the stroke and at line ends. |
| Analytic coverage | Draw padded line quads and 16-sided bounding annuli. A [fragment shader](../test/benchmark/aa/Coverage.slang) estimates how much of a square pixel lies inside each stroke. It uses local tangents for circles and multiplies cap and side coverage near line corners. |

The fine controls remove the transparent center fan of an outlined circle
as well as changing its segment count. The analytic path bounds its fragment
work to the stroke neighborhood and records relatively little geometry.
These timing differences include the costs of those choices. They do not
isolate a shader instruction or predict the cost of a filled cockpit, cached
geometry, arbitrary paths or a full-screen camera feed.

The experimental shader carries signed stroke width in the vertex alpha
channel and local coordinates in the texture coordinates. It assumes opaque
strokes and native pixel scale. It does not implement general opacity, path
joins or nonuniform transforms. The benchmark keeps all eight renderers
resident per resolution. At 4K a single RGBA8 image is about 31.6 MiB, an
additional 4× attachment or 2×2 source about 126.6 MiB, and the combined
color targets about 759 MiB before driver overhead.

## Measurement protocol

- [Precompute](../test/benchmark/aa/main.cpp) 192 deterministic sets of
  strokes. Every timed frame rebuilds the geometry, clears the target,
  records the draws and calls `display()`. There is no swapchain or vsync.
- For each method, run 64 warmup frames and drain the device. Time 192
  frames including a single `waitIdle()` at the end. Divide wall time by 192.
  This measures sustained CPU and GPU throughput with overlapping work.
- Rotate the starting method in each of 16 blocks per run. Each method
  occupies each position twice. Run Direct3D 12, Vulkan, Vulkan, Direct3D 12
  sequentially and pool the 32 block means for each backend and case.
- Capture adjacent frames starting at 0, 48, 96 and 144 outside timing.
  The [CPU reference](../test/benchmark/aa/Quality.cpp) samples ideal
  rectangles and circular bands at an 8×8 grid of subpixel centers, blends
  in submission order, then averages and rounds each channel. It is a
  finite approximation, particularly near intersections and very thin edges.
- Sum squared differences across all RGB channels of the first frame of
  each pair. For motion, compare the two frames' signed changes against
  the reference changes. For both scores, divide the pooled sum by three
  times the total count of pixels lit in either reference frame of each
  pair, then take the square root. False positives anywhere count. Blank
  or mismatched images fail. The repeat runs gave identical per-pair
  metrics at the four decimal places printed. Motion error is a proxy for
  shimmer over four transitions. A longer animation still needs visual review.

## Smooth lines

Use `fungl-aa-benchmark --lines` to compare the [public line API](../README.md#line-edges-widths-and-caps)
with the opaque prototype and hard fills. This mode keeps the 254 moving
and static segments and drops the 17 rings from every method and reference.
The `smooth` case sets `RenderState::edges` once on the instrument drawable.

The [renderer](../src/TriangleRenderer.cpp) draws adjacent compatible quads
as instances in painter order. A line still occupies six ordinary vertices.
The first three positions define its transformed axes. The first two unused
texture coordinates carry cap and width parameters when needed. All four
color channels remain available for the stroke. A retained quad can be
replayed with different widths in target pixels as the camera zooms, or with
a fixed pixel width, without a second upload.

The [vertex shader](../src/Analytic.slang) projects the stroke into target
pixels. It pads smooth strokes far enough to reach each partially covered
pixel center, or all samples of that pixel on a multisampled target. The
fragment shader integrates each straight edge across a square pixel and
multiplies the coverage along both axes near corners. Round caps use a local
tangent limited by the stroke's bounding rectangle. The [rendering tests](../test/LineRendering.test.cpp)
cover round caps, zoom, fractional coverage, transparency and additive
blending. The timed panel uses flat caps and opaque colors.

The hardware, drivers, frame counts and quality protocol match the full panel.
Each line-only run rotates three methods over 18 blocks. The [summary](instrument-lines.csv)
pools two runs per backend. Times are median **µs per completed frame** across
36 blocks. The last two columns give RMS error in RGB channel units from
0 to 255. Both backends agree to the precision shown.

| Size | Method | Direct3D 12 | Vulkan | Image error | Motion error |
| --- | --- | ---: | ---: | ---: | ---: |
| 1080p | Hard | 90.83 | 30.79 | 45.736 | 49.637 |
| 1080p | Prototype | 30.63 | 30.82 | 1.835 | 2.500 |
| 1080p | Smooth | 30.42 | 30.84 | 1.829 | 2.494 |
| 1440p | Hard | 78.43 | 31.13 | 42.094 | 50.511 |
| 1440p | Prototype | 31.93 | 31.81 | 2.520 | 2.317 |
| 1440p | Smooth | 30.95 | 32.08 | 2.509 | 2.313 |
| 4K | Hard | 97.43 | 30.53 | 44.562 | 48.768 |
| 4K | Prototype | 33.89 | 29.72 | 1.813 | 2.401 |
| 4K | Smooth | 35.85 | 30.13 | 1.802 | 2.386 |

At 4K, smooth lines reduced motion error by about 95% compared with hard
fills. Vulkan medians stayed within 1 µs of hard fills at all three sizes.
Direct3D 12 timing varied substantially. For example, the 1440p hard-fill
medians were 65.21 and 94.23 µs across runs, and hard fills at 4K had a
median absolute deviation of 34.78 µs. These measurements leave the relative
cost on Direct3D 12 uncertain.

## Reproduce on Windows

Use the [Windows developer environment](../README.md#windows) with the
static Release preset and tests enabled. Run in PowerShell 7.4 or newer
from the repository root. Keep other GPU workloads idle. To reproduce the
line-only table, add `--lines` after the executable name in both loops and
use a separate output directory such as `build/lines`.

```powershell
cmake --preset windows-release
cmake --build --preset windows-release --target fungl-aa-benchmark fungl-tests
$env:SDL_LOGGING = '*=info'
New-Item -ItemType Directory -Force build/aa | Out-Null
foreach ($driver in 'direct3d12','vulkan') {
    $env:SDL_GPU_DRIVER = $driver
    $base = "build/aa/$driver"
    & .\build\windows-release\test\fungl-aa-benchmark.exe --images $base > "$base.csv" 2> "$base.log"
    if ($LASTEXITCODE -ne 0) { throw "Benchmark failed for $driver" }
}
foreach ($driver in 'vulkan','direct3d12') {
    $env:SDL_GPU_DRIVER = $driver
    $base = "build/aa/$driver-repeat"
    & .\build\windows-release\test\fungl-aa-benchmark.exe > "$base.csv" 2> "$base.log"
    if ($LASTEXITCODE -ne 0) { throw "Repeat failed for $driver" }
}
```

Verify the driver and adapter in each log. In the CSV, `index` means the
block number for timing rows or first frame for quality rows. With
`--images`, each resolution gets a reference, one capture per method and
one absolute RGB difference image per method for frame 0. Examine the PNGs
at native scale or with nearest-neighbor magnification. They live under
the ignored build tree. The [automated tests](../test/Antialiasing.test.cpp)
check known pixel coverage, movement, resolve, sampling and shader
compatibility without imposing timing thresholds.
