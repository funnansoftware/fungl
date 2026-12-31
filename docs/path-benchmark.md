# Updating vector paths

**Use smooth circles and lines for radar contacts.** When all 48 contacts
changed, analytic primitives had the shortest completed frame time and
the lowest image and motion errors at every resolution on Direct3D 12,
Vulkan, Metal and WebGPU. At 4K on the Apple M4, they took **163.51 µs on
Metal** and **249.73 µs on WebGPU**. For custom symbols, move retained
paths with `setTransform` and reuse prepared paths when the set of shapes
is known.

**The 48-fill rebuild fell from 30.41 to 0.61 ms on Direct3D 12 at
1080p.** The new completed time was within 0.01 ms of using prepared
fills at every resolution. Prepared fills still saved CPU edit time.

## Why rebuilding fills was slow

In the [original run](https://github.com/funnansoftware/fungl/blob/7c6ab08ef05f7b0d60829c5d57e7a98ced8ad7c7/docs/path-benchmark.csv),
the 1080p Direct3D 12 rebuild took 30.41 ms. Only 0.10 ms was inside
the CPU edit timer. Each new fill had its own 12 edge records and a new
384-byte storage buffer. The Direct3D 12 backend in this SDL build
creates a committed resource for each buffer. Vulkan can suballocate
small buffers.

For a separate diagnostic run, we timed the 48 calls to
`SDL_CreateGPUBuffer` during each frame with a steady clock. The median
sum per frame was **29.66 ms on Direct3D 12** and **0.017 ms on Vulkan**
over two 64-frame blocks at 1080p after 16 warmup frames per block.
Those probes were removed before measuring the results below.

[Path bindings](../src/PathBindings.cpp) now stage new paths together
and reuse storage when the last path using it expires. A transfer can
cycle to another backing resource while an earlier frame is still
reading. In a first pass, recycling individual buffers and batching the
transfers brought the Direct3D 12 result to 2.89 ms. Cycling could still
require a new resource for each of the 48 paths.

The [Direct3D 12 shader](../src/Path.slang) now reads each path at a
byte offset in a shared buffer. The 48 fills fit in one 18 KiB upload.
Pages hold up to 64 KiB so that a single retained path can only keep
a bounded amount of unrelated data alive. Larger paths get dedicated
storage. Vulkan, Metal and WebGPU each bind a separate structured buffer
per path. Unused buffers are available for reuse during the next frame.

The table compares **median milliseconds per completed frame** when
all 48 fills change. Both runs used the same benchmark and hardware.
Timings include submission and completion across each block. They do
not measure the slowest individual frame or first-use allocation cost.

| Resolution | D3D12 before | D3D12 after | Vulkan before | Vulkan after |
| --- | ---: | ---: | ---: | ---: |
| 1080p | 30.411 | 0.614 | 0.516 | 0.476 |
| 1440p | 28.283 | 0.755 | 0.557 | 0.520 |
| 4K | 28.770 | 1.249 | 0.649 | 0.635 |

Direct3D 12 rebuilds took 96–98% less time. The Vulkan medians also
fell, but the differences at 1080p and 1440p are comparable to the
variation between blocks. The 36 quality rows and all 78 PNGs
(captures, references and differences) were identical to the originals
when compared within each backend.

The [fill regression tests](../test/FillRendering.test.cpp) also change
path sizes around an unchanged fill and draw a gradient larger than one
page. A [shader test](../test/ShaderRendering.test.cpp) verifies that a
custom shader gets its parameters back after the built-in path shader
uses the same fragment uniform slot.

## Completed frame time

The [full results](path-benchmark.csv) cover 98,304 measured frames per
backend. The tables show **median microseconds per completed frame**
across 16 blocks, including edits. All 48 contacts change position, radius
and heading (`rebuild`). Each mixed layout draws 24 analytic and 24
tessellated contacts in one frame.

Compare layouts within a backend. The two machines used different GPUs
and toolchains, and the WebGPU times include WebAssembly and browser
overhead. Read small differences against the median absolute deviations
in the CSV.

### Direct3D 12 and Vulkan

The Windows runs used Windows 11 build 26300 with a Ryzen 9 9950X3D and
Radeon RX 9070 XT. The static `windows-release` build used MSVC 19.51.36257.
SDL reported Direct3D 12 driver 32.0.32031.5009 and Vulkan driver 26.12.1
(LLPC). The drivers ran sequentially on the same machine.

| Layout | D3D12 1080p | D3D12 1440p | D3D12 4K | Vulkan 1080p | Vulkan 1440p | Vulkan 4K |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Analytic | 33.50 | 34.27 | 40.86 | 32.28 | 34.62 | 39.20 |
| Analytic left, mesh right | 134.39 | 161.08 | 187.27 | 132.49 | 147.36 | 164.54 |
| Mesh left, analytic right | 137.81 | 163.99 | 186.55 | 130.89 | 145.14 | 166.51 |
| Mesh | 237.49 | 276.05 | 341.88 | 215.43 | 251.82 | 283.78 |
| Vector stroke | 235.98 | 250.12 | 258.68 | 245.47 | 247.50 | 247.76 |
| Vector fill | 613.92 | 755.43 | 1249.38 | 475.78 | 520.18 | 634.58 |

Tessellated meshes took 6.7–8.4 times as long as analytic primitives.
Both mixed layouts landed between the two controls. Swapping sides had
no consistent advantage. At 1080p, editing all 48 analytic contacts took
4.75 µs of CPU time on Direct3D 12 and 4.76 µs on Vulkan. Tessellating
all 48 took 119.97 and 125.05 µs. Replaying the unchanged analytic and
mesh frames produced similar times on each backend, around 31–32 µs on
Direct3D 12 and 29 µs on Vulkan.

### Metal and WebGPU

Both runs used an Apple M4 on macOS 26.5.1. The static Metal Release build
used Clang 22.1.8. The [WebGPU run](#apple-m4-measurement-setup) used
Emscripten 6.0.9 and Chrome 159.0.8154.113 with the Apple `metal-3`
hardware adapter.

| Layout | Metal 1080p | Metal 1440p | Metal 4K | WebGPU 1080p | WebGPU 1440p | WebGPU 4K |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Analytic | 81.63 | 86.89 | 163.51 | 134.84 | 119.69 | 249.73 |
| Analytic left, mesh right | 137.56 | 155.45 | 191.94 | 549.34 | 613.55 | 720.27 |
| Mesh left, analytic right | 138.68 | 159.88 | 193.39 | 557.81 | 614.69 | 723.59 |
| Mesh | 248.25 | 289.70 | 357.13 | 1010.98 | 1166.72 | 1358.28 |
| Vector stroke | 141.04 | 141.40 | 176.19 | 511.95 | 533.55 | 509.57 |
| Vector fill | 2376.24 | 3268.83 | 4678.80 | 3591.05 | 4775.04 | 6965.78 |

At 4K, tessellating every contact took 2.2 times as long as drawing
analytic primitives on Metal and 5.4 times as long on WebGPU. A vector
stroke was the next fastest option on both backends. On WebGPU the
1080p analytic median exceeded the 1440p median by 15.16 µs, less than
the 1080p median absolute deviation of 20.27 µs.

## Vector path updates at 1080p

Both columns for each backend are in **µs per frame**. The completed time
already includes the CPU edit. Compare `transform` with `reposition` for
motion alone and `prepared` with `rebuild` for changing shapes.

### Direct3D 12 and Vulkan updates

| Path | Update | D3D12 edit | D3D12 completed | Vulkan edit | Vulkan completed |
| --- | --- | ---: | ---: | ---: | ---: |
| stroke | replay | 0.02 | 31.66 | 0.02 | 30.09 |
| stroke | transform | 0.38 | 41.85 | 0.39 | 40.28 |
| stroke | reposition | 199.58 | 239.68 | 199.37 | 241.34 |
| stroke | sparse | 8.70 | 32.46 | 8.56 | 29.95 |
| stroke | rebuild | 197.85 | 235.98 | 199.92 | 245.47 |
| stroke | prepared | 1.07 | 41.78 | 1.13 | 40.69 |
| fill | replay | 0.03 | 648.02 | 0.02 | 417.77 |
| fill | transform | 0.51 | 613.76 | 0.37 | 398.33 |
| fill | reposition | 70.23 | 616.17 | 67.91 | 477.42 |
| fill | sparse | 5.53 | 649.61 | 3.50 | 425.43 |
| fill | rebuild | 69.07 | 613.92 | 66.46 | 475.78 |
| fill | prepared | 1.26 | 606.74 | 1.13 | 390.62 |

Moving all 48 strokes by transform took less than 0.5 µs of CPU edit time
on either backend. Baking the new position into each stroke took about
200 µs. Rebuilding just two strokes kept completed time close to replay.

Preparing the fills in advance reduced CPU edits from 69.07 to 1.26 µs on
Direct3D 12 and from 66.46 to 1.13 µs on Vulkan. CPU and GPU work can
overlap. Saving CPU time does not guarantee the same reduction in
completed frame time.

### Metal and WebGPU updates

| Path | Update | Metal edit | Metal completed | WebGPU edit | WebGPU completed |
| --- | --- | ---: | ---: | ---: | ---: |
| stroke | replay | 0.02 | 70.79 | 0.35 | 186.41 |
| stroke | transform | 0.37 | 91.19 | 1.37 | 223.87 |
| stroke | reposition | 110.42 | 138.77 | 280.55 | 487.62 |
| stroke | sparse | 4.88 | 88.00 | 15.16 | 206.88 |
| stroke | rebuild | 111.90 | 141.04 | 285.63 | 511.95 |
| stroke | prepared | 1.07 | 90.47 | 8.01 | 285.04 |
| fill | replay | 0.02 | 2349.15 | 0.23 | 3580.59 |
| fill | transform | 0.36 | 2356.22 | 0.94 | 3503.28 |
| fill | reposition | 51.52 | 2357.57 | 69.80 | 3526.91 |
| fill | sparse | 2.59 | 2354.79 | 4.84 | 3514.38 |
| fill | rebuild | 43.97 | 2376.24 | 70.16 | 3591.05 |
| fill | prepared | 0.88 | 2370.39 | 8.28 | 3587.42 |

Preparing all 16 phases reduced completed stroke time at 1080p by 36%
on Metal and 44% on WebGPU. At 4K on Metal the same change cut CPU edit
time from 114.96 to 1.06 µs, yet both frames took about 176 µs to complete.

Preparing fills at 1080p saved 98% of CPU edit time on Metal and 88%
on WebGPU. Completed times stayed within 6 µs of rebuilding on each
backend. Even replaying unchanged fills took 2.35 ms on Metal and
3.58 ms on WebGPU.

## Image quality

The tables show **image RMS / motion RMS** in 8-bit RGB units. Lower
errors are better. At all three sizes on all four backends, each half
of both mixed captures matched its single-method control pixel for pixel.
Triangle counts were the same across backends.

**Direct3D 12 and Vulkan.** The table shows Direct3D 12. Vulkan's RMS
measurements differed by less than 0.001 in every case.

| Layout | Triangles at 1080p | Triangles at 4K | 1080p | 1440p | 4K |
| --- | ---: | ---: | ---: | ---: | ---: |
| Analytic | 192 | 192 | 1.333 / 1.933 | 1.359 / 1.921 | 1.337 / 1.877 |
| Analytic left, mesh right | 10152 | 14184 | 2.546 / 3.591 | 2.509 / 3.486 | 2.414 / 3.389 |
| Mesh | 20112 | 28176 | 3.345 / 4.696 | 3.278 / 4.540 | 3.141 / 4.410 |
| Vector stroke | 3168 | 3168 | 1.405 / 2.043 | 1.459 / 2.067 | 1.524 / 2.130 |
| Vector fill | 96 | 96 | 2.035 / 2.954 | 2.065 / 2.962 | 2.097 / 2.969 |

**Metal and WebGPU.** The table shows Metal. WebGPU matched to three
decimal places except for 1440p fill motion RMS (2.963). Of the 18
captured frames, 13 were identical between backends. The other five
differed at one to three pixels each, by one 8-bit value per affected
channel.

| Layout | 1080p | 1440p | 4K |
| --- | ---: | ---: | ---: |
| Analytic | 1.332 / 1.931 | 1.356 / 1.918 | 1.335 / 1.874 |
| Analytic left, mesh right | 2.537 / 3.583 | 2.500 / 3.477 | 2.405 / 3.381 |
| Mesh left, analytic right | 2.537 / 3.583 | 2.499 / 3.477 | 2.405 / 3.381 |
| Mesh | 3.331 / 4.685 | 3.264 / 4.528 | 3.129 / 4.398 |
| Vector stroke | 1.403 / 2.040 | 1.459 / 2.066 | 1.522 / 2.128 |
| Vector fill | 2.036 / 2.954 | 2.065 / 2.962 | 2.097 / 2.969 |

The vector stroke tracked the ideal ring more closely than the fringe
mesh. The fill used the fewest triangles, but its fragment shader still
evaluated the compound path across the contact's entire bounding box.

## Workload

The [benchmark](../test/benchmark/paths/main.cpp) draws 48 radar contacts
in one retained `RenderList` on one single-sample offscreen target. Both
halves show the same 24 contacts, with one half translated by half the
target width. The mixed case draws the analytic half first and the mesh
half second. A second case reverses the assignments. Each half stays
contiguous in painter order, so this measures a single transition between
the two methods. It doesn't model interleaving a different material at
every contact.

Each contact is a two-pixel-wide ring and a separate flat-ended heading
line. The [inputs](../test/benchmark/paths/Workload.cpp) cover 16 phases.
At 1080p the radius ranges from 15 to 21 pixels, the heading line is 36
pixels long and the center moves on an eight-pixel orbit. At larger sizes,
positions and lengths scale with target height while width stays at two
physical pixels.

The four [representations](../test/benchmark/paths/Geometry.cpp) draw the
same intended shape.

| CSV layout | Geometry per contact |
| --- | --- |
| `analytic` | Built-in smooth `Circle` outline and `Line`, each on one quad. |
| `mesh` | CPU tessellation of the ring and line into triangles with one-pixel alpha fringes using the [instrument benchmark](../test/benchmark/aa/Instrument.cpp). |
| `stroke` | One `fungl.vector` stroke with four cubic quarters and a detached line. The shader evaluates the Bézier spans analytically. |
| `fill` | One even-odd `fungl.vector` fill with two concentric four-cubic contours and a rectangular leader. The shader tests winding inside one bounding quad. |

The mesh is a benchmark implementation for these particular contours.
The two public vector representations both use the analytic renderer.
The cubic quarters approximate a circle, so even exact evaluation can
produce a small difference from the ideal ring.

The analytic primitives, vector strokes and vector fills all explicitly
select `EdgeMode::Smooth`. For a direct comparison with the library's
`EdgeMode::Hard` default, see the [line benchmark](instrument-antialiasing.md#smooth-lines).

## Measuring edits

| CSV mode | IDs edited per frame | Operation |
| --- | ---: | --- |
| `replay` | 0 | Submit the original frame unchanged. The edit timer measures its own overhead and an empty call. |
| `transform` | 48 | Move the original contacts with `RenderList::setTransform`. Keep radii and headings fixed. |
| `reposition` | 48 | Bake those same positions into fresh geometry and call `RenderList::update`. |
| `sparse` | 2 | Rebuild the first contact on each side with a new position, radius and heading. Keep the other 46 unchanged. |
| `rebuild` | 48 | Rebuild every contact with a new position, radius and heading. |
| `prepared` | 48 | Call `update` with the exact stroke or fill for that phase, prepared before timing. |

The prepared case trades memory for predictable edits. It keeps 16 × 48
paths alive and warms every phase. This models a finite animation or a
library of known shapes. A free-form edit can still require new geometry.
Two sparse replacements measure two IDs, with no assumption about the
number of [retained pages](hybrid-retained-renderer.md) the renderer rewrites.

**Edit time** measures the CPU work inside each edit, including path
construction, preparation or tessellation where applicable and the
retained-list mutation. The benchmark computes the animation inputs before
timing. **Completed time** starts before the first edit and includes edits,
clear, drawing, submission and a final `RenderTexture::waitIdle()`. CPU and
GPU work can overlap across frames. Subtracting the edit time cannot
isolate GPU execution time.

Each of the 32 cases runs 16 warmup frames, drains the device, then runs
64 measured frames and drains it again. Timing covers four complete
animation cycles. Trial order rotates and reverses across 16 blocks. Each
trial owns its retained list and any cached phases. The benchmark creates
one target per resolution. Capture, reference generation, disk I/O, text,
simulation and window presentation are outside the timer.

## Checking the image

The benchmark captures phases 4 and 5 of the rebuild sequence for each
layout. An [independent CPU reference](../test/benchmark/aa/Quality.cpp)
samples the ideal ring and line on an 8 × 8 grid per pixel. The first
frame supplies the mean absolute, root mean square (RMS) and peak errors
in 8-bit RGB units. Motion RMS measures the error in the change from one
frame to the next. Both RMS values use the number of RGB channels in
pixels lit by either reference frame as the denominator. Stray pixels
elsewhere still count toward the error.

The CSV puts these measurements and the first frame's public
`DrawList::triangles()` count on the `rebuild` rows. The
[regression tests](../test/PathBenchmark.test.cpp) check each half of a
mixed frame against its own control, compare prepared and rebuilt paths,
check that sparse edits preserve neighbors and compare two ways of moving
the same contacts.

## Reproduce on Windows

Use a [developer environment](../README.md#windows) with the static Release
preset and tests enabled. Keep other GPU work idle and run the drivers
sequentially from the repository root.

```powershell
cmake --preset windows-release
cmake --build --preset windows-release --target fungl-path-benchmark fungl-tests
$env:SDL_LOGGING = '*=info'
New-Item -ItemType Directory -Force build/path-benchmark | Out-Null
foreach ($driver in 'direct3d12','vulkan') {
    $env:SDL_GPU_DRIVER = $driver
    $base = "build/path-benchmark/$driver"
    & .\build\windows-release\test\fungl-path-benchmark.exe --images $base > "$base.csv" 2> "$base.log"
    if ($LASTEXITCODE -ne 0) { throw "Benchmark failed for $driver" }
    & .\build\windows-release\test\fungl-tests.exe '--gtest_filter=UNIT_PathBenchmark.*:GPU_PathBenchmark.*'
    if ($LASTEXITCODE -ne 0) { throw "Workload checks failed for $driver" }
}
```

Check the SDL driver and adapter in each log. Omit `--images` to skip
saving PNGs, or add `--check` to skip timing. The executable writes one
CSV row per case and block and one `quality` row per layout and resolution.
The timing columns already give block means in microseconds per frame.
For each case take the median across blocks. The median absolute deviation
(MAD) is the median of the absolute differences between the block means
and their median.

## Apple M4 measurement setup

We ran the full sequence once per backend on the same machine. Metal ran
first at [28775d9](https://github.com/funnansoftware/fungl/commit/28775d9c638e8e660126db508a3fc2c3b336202d).
WebGPU used the [shader fix](https://github.com/funnansoftware/fungl/commit/c4c447676b939fe7340e69c573fdbee4e0d77573)
described below. Repeating the Metal image checks after the fix produced
the same 18 quality rows and 39 PNGs.

For Metal, use the [macOS prerequisites](../README.md#macos-on-apple-silicon)
and the static Release preset.

```sh
cmake --preset arm64-macos-clang-release
cmake --build --preset arm64-macos-clang-release --target fungl-path-benchmark fungl-tests
mkdir -p build/path-benchmark
export SDL_LOGGING='*=info' SDL_GPU_DRIVER=metal
build/arm64-macos-clang-release/test/fungl-path-benchmark --images build/path-benchmark/metal \
  >build/path-benchmark/metal.csv 2>build/path-benchmark/metal.log
build/arm64-macos-clang-release/test/fungl-tests '--gtest_filter=UNIT_PathBenchmark.*:GPU_PathBenchmark.*'
```

### Run the WebGPU path benchmark

Follow the [WebGPU setup](../README.md#webgpu-benchmarks) and use the
same `fungl-path-benchmark` target with the Emscripten Release preset.

```sh
cmake --preset arm64-macos-emcc-release
cmake --build --preset arm64-macos-emcc-release --target fungl-path-benchmark
paths=build/arm64-macos-emcc-release/test/fungl-path-benchmark.js
mkdir -p build/path-benchmark
python3 test/benchmark/webgpu.py "$paths" --images build/path-benchmark/webgpu \
  >build/path-benchmark/webgpu.csv 2>build/path-benchmark/webgpu.log
```

Check the hardware adapter in the log. A complete run produces 1,536
timing rows and 18 quality rows. Pass `--check` to collect only the
quality rows. With `--images`, both modes save the same 39 PNGs.

The published WebGPU timings used a local Emscripten target. The
[project target](../test/CMakeLists.txt) now builds the same workload
with the same render counters, built-in WGSL shaders and
[SDL idle-wait fix](instrument-antialiasing.md#webgpu-idle-waits).
Completed times include the browser yielding during idle waits.

**Check the path shader before timing.** Compiling the fragment alone
with Slang 2026.23.1 left flat interpolation attributes without locations
on a WGSL helper struct. Chrome rejected the module and the fill images
were invalid. The [WebGPU build](../src/CMakeLists.txt) now compiles
`pathMain` with `smoothVertexMain` so Slang assigns the matching locations.
Only the corrected run is in the CSV.
