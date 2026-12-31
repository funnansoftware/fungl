# Updating vector paths

**Use smooth circles and lines for radar contacts.** When all 48 contacts
changed, a frame of tessellated meshes took 6.7–8.4 times as long as a
frame of analytic primitives. The primitives also had the lowest image
and motion errors on both backends. For custom symbols, move retained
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
storage. Vulkan continues to bind a separate structured buffer per
path. Unused buffers are available for reuse during the next frame.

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
backend on Windows 11 build 26300 with a Ryzen 9 9950X3D and Radeon RX
9070 XT. The static `windows-release` build used MSVC 19.51.36257. SDL
reported Direct3D 12 driver 32.0.32031.5009 and Vulkan driver 26.12.1
(LLPC). The drivers ran sequentially on the same machine.

Values are **median microseconds per completed frame** across 16 blocks,
including edits. Here all 48 contacts change position, radius and heading.
The two mixed rows each draw 24 analytic and 24 tessellated contacts in
one frame. Small differences should be read against the median absolute
deviations in the CSV.

| Layout | D3D12 1080p | D3D12 1440p | D3D12 4K | Vulkan 1080p | Vulkan 1440p | Vulkan 4K |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Analytic | 33.50 | 34.27 | 40.86 | 32.28 | 34.62 | 39.20 |
| Analytic left, mesh right | 134.39 | 161.08 | 187.27 | 132.49 | 147.36 | 164.54 |
| Mesh left, analytic right | 137.81 | 163.99 | 186.55 | 130.89 | 145.14 | 166.51 |
| Mesh | 237.49 | 276.05 | 341.88 | 215.43 | 251.82 | 283.78 |
| Vector stroke | 235.98 | 250.12 | 258.68 | 245.47 | 247.50 | 247.76 |
| Vector fill | 613.92 | 755.43 | 1249.38 | 475.78 | 520.18 | 634.58 |

Both mixed layouts landed between the two controls. Swapping sides had
no consistent advantage. At 1080p, editing all 48 analytic contacts took
4.75 µs of CPU time on Direct3D 12 and 4.76 µs on Vulkan. Tessellating
all 48 took 119.97 and 125.05 µs. Replaying the unchanged analytic and
mesh frames produced similar times on each backend, around 31–32 µs on
Direct3D 12 and 29 µs on Vulkan.

## Vector path updates at 1080p

Both columns for each backend are in **µs per frame**. The completed time
already includes the CPU edit. Compare `transform` with `reposition` for
motion alone and `prepared` with `rebuild` for changing shapes.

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

## Image quality

The table shows Direct3D 12 triangle counts and **image RMS / motion RMS**
in 8-bit RGB units. Lower errors are better. Vulkan's RMS measurements
differed by less than 0.001 in every case. In the saved captures, both
mixed layouts matched their respective single-method controls pixel for
pixel on each half at all three sizes on both backends.

| Layout | Triangles at 1080p | Triangles at 4K | 1080p | 1440p | 4K |
| --- | ---: | ---: | ---: | ---: | ---: |
| Analytic | 192 | 192 | 1.333 / 1.933 | 1.359 / 1.921 | 1.337 / 1.877 |
| Analytic left, mesh right | 10152 | 14184 | 2.546 / 3.591 | 2.509 / 3.486 | 2.414 / 3.389 |
| Mesh | 20112 | 28176 | 3.345 / 4.696 | 3.278 / 4.540 | 3.141 / 4.410 |
| Vector stroke | 3168 | 3168 | 1.405 / 2.043 | 1.459 / 2.067 | 1.524 / 2.130 |
| Vector fill | 96 | 96 | 2.035 / 2.954 | 2.065 / 2.962 | 2.097 / 2.969 |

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
