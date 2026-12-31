# Updating vector paths

**Use smooth circles and lines for radar contacts.** When all 48 contacts
changed, a frame of tessellated meshes took 6.8–8.5 times as long as a
frame of analytic primitives. The primitives also had the lowest image
and motion errors on both backends. For custom symbols, move retained
paths with `setTransform` and reuse prepared paths when the set of shapes
is known.

**Fresh fills are expensive on Direct3D 12 on this machine.** At 1080p,
rebuilding 48 compound fills took 30.41 ms per completed frame, exceeding
the 16.67 ms budget at 60 Hz. Replacing them with the same prepared
shapes took 0.72 ms. Vulkan took 0.52 and 0.39 ms respectively.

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
| Analytic | 35.79 | 33.50 | 43.64 | 29.86 | 32.12 | 32.94 |
| Analytic left, mesh right | 137.94 | 151.13 | 184.03 | 121.99 | 139.63 | 158.31 |
| Mesh left, analytic right | 136.93 | 153.98 | 177.63 | 119.34 | 138.50 | 162.53 |
| Mesh | 243.83 | 280.82 | 326.41 | 205.90 | 240.61 | 281.04 |
| Vector stroke | 240.12 | 240.81 | 244.97 | 238.41 | 248.73 | 240.93 |
| Vector fill | 30410.67 | 28282.80 | 28770.33 | 516.23 | 557.20 | 649.41 |

Both mixed layouts landed between the two controls. Swapping sides had
no consistent advantage. At 1080p, editing all 48 analytic contacts took
5.20 µs of CPU time on Direct3D 12 and 4.71 µs on Vulkan. Tessellating
all 48 took 120.93 and 118.58 µs. Replaying the unchanged analytic and
mesh frames produced similar times on each backend, around 33–34 µs on
Direct3D 12 and 28–29 µs on Vulkan.

## Vector path updates at 1080p

Both columns for each backend are in **µs per frame**. The completed time
already includes the CPU edit. Compare `transform` with `reposition` for
motion alone and `prepared` with `rebuild` for changing shapes.

| Path | Update | D3D12 edit | D3D12 completed | Vulkan edit | Vulkan completed |
| --- | --- | ---: | ---: | ---: | ---: |
| stroke | replay | 0.02 | 33.57 | 0.02 | 29.74 |
| stroke | transform | 0.42 | 42.57 | 0.35 | 36.49 |
| stroke | reposition | 217.39 | 260.13 | 198.83 | 238.02 |
| stroke | sparse | 9.95 | 34.30 | 8.39 | 29.75 |
| stroke | rebuild | 201.90 | 240.12 | 198.05 | 238.41 |
| stroke | prepared | 1.37 | 50.36 | 1.03 | 36.71 |
| fill | replay | 0.03 | 633.62 | 0.02 | 414.06 |
| fill | transform | 0.47 | 604.06 | 0.36 | 392.01 |
| fill | reposition | 103.77 | 30658.89 | 71.52 | 521.13 |
| fill | sparse | 8.26 | 1304.25 | 3.69 | 421.47 |
| fill | rebuild | 103.11 | 30410.67 | 71.98 | 516.23 |
| fill | prepared | 1.91 | 719.08 | 1.04 | 387.05 |

Moving all 48 strokes by transform took less than 0.5 µs of CPU edit time
on either backend. Baking the new position into each stroke took about
200 µs. Rebuilding just two strokes kept completed time close to replay.

For fills the CPU edit timer accounts for only 0.10 ms of the 30.41 ms
Direct3D 12 result. All 48 Direct3D 12 block means for full fill rebuilds
across the three resolutions exceeded 27 ms. Even changing only the
positions by rebuilding produced a similar cost. A fresh fill requires
the renderer to [create and upload a buffer](../src/PathBindings.cpp)
for its edge records. Prepared fills can reuse those buffers. Buffer
creation, uploads and retirement are worth profiling next. These timings
alone cannot attribute the difference to any one of them.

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
