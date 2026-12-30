# One scene, two views

On the 2048 × 2048 scene, [per-view culling](#per-view-culling) saved
**136.4 µs per completed frame on Direct3D 12** and **93.7 µs on Vulkan**
when a visible tile moved. The first frame cost an extra 3.32 ms and
3.15 ms respectively. The experiment is opt-in.

With [eight times as much geometry](#offscreen-geometry) and identical
visible pixels, moving a tile outside both views added **139.9 µs per
completed frame on Direct3D 12** and **120.8 µs on Vulkan**. Both scenes
uploaded the same 12 KiB for the edit. The first frame back showed the
edited tile in the correct painter order on both backends.

With [shared vertex uploads](#shared-vertex-uploads), two views of the same
scene snapshot draw twice and upload changed vertices once. On Direct3D 12
and Vulkan, moving one tile took **12 KiB total** and moving all 16,384
rectangles took **3 MiB total**. Both are half the previous transfer size.
For batched motion the median paired saving per completed frame was
**102.3 µs on Direct3D 12** and **72.9 µs on Vulkan**.
Unchanged frames and camera motion needed no vertex uploads in either build.

The earlier [Metal](#metal-results), [Windows](#windows-results) and
transform measurements used a separate vertex buffer per submission.
The shared upload comparison reruns both builds on the same machine.

In the earlier two-view runs, moving four nested groups per tile instead of
applying the same motion once added **711.5 µs per completed frame on Direct3D 12**
and **713.6 µs on Vulkan**. The [Metal run](#metal-results) on a different
machine measured 331 µs. On each backend, both paths produced identical
pixels and uploaded 6 MiB per frame. [Batching the transforms](#batched-transforms)
keeps all 1,024 local edits and resolves their overlapping subtrees once.

For [sparse motion](#sparse-and-independent-branches), overlap mattered
more than the edit count. Four edits on separate branches were cheaper
individually. Four edits along one chain were cheaper in a batch.

## Run the benchmark

Use a native static Release build with tests enabled. The benchmark uses
private renderer counters and runs separately from CTest. It needs a GPU
and a working video driver. It renders offscreen without a swapchain.

On [Apple Silicon](../README.md#macos-on-apple-silicon), run these commands from the repository root.

```sh
cmake --preset arm64-macos-clang-release
cmake --build --preset arm64-macos-clang-release --target fungl-scene-benchmark
SDL_GPU_DRIVER=metal ./build/arm64-macos-clang-release/test/fungl-scene-benchmark
SDL_GPU_DRIVER=metal ./build/arm64-macos-clang-release/test/fungl-scene-benchmark --csv > build/scene.csv
```

On [Linux](../README.md#linux), substitute `linux-clang-release` and
`SDL_GPU_DRIVER=vulkan`. On [Windows](../README.md#windows), use a
Developer PowerShell. To reproduce the [Windows results](#windows-results),
collect three runs per backend, one process at a time.

```powershell
cmake --preset windows-release
cmake --build --preset windows-release --target fungl-scene-benchmark fungl-tests fungl-allocation-tests
foreach ($run in 1..3) {
    foreach ($driver in 'direct3d12', 'vulkan') {
        $env:SDL_GPU_DRIVER = $driver
        .\build\windows-release\test\fungl-scene-benchmark.exe --csv > "build/$driver-$run.csv"
        if ($LASTEXITCODE -ne 0) { throw "Benchmark failed for $driver on run $run" }
    }
}
```

The default output gives medians. `--csv` writes the 128 individual
block results to standard output, including the actual driver. Each row
reports per-frame means. Pair rows by case and block within a run to
compare view counts. To compare two edit paths, match the backend, run,
view count and block. The original Metal and Windows tables predate
the eighth case.

For the [sparse and independent branch comparison](#sparse-and-independent-branches),
add `--edits`. This mode holds the view count at two. It prints medians by
default or 480 rows per run with `--edits --csv`. After the same Windows build,
collect the paired samples with the following commands.

```powershell
foreach ($run in 1..3) {
    foreach ($driver in 'direct3d12', 'vulkan') {
        $env:SDL_GPU_DRIVER = $driver
        .\build\windows-release\test\fungl-scene-benchmark.exe --edits --csv > "build/edits-$driver-$run.csv"
        if ($LASTEXITCODE -ne 0) { throw "Edit benchmark failed for $driver on run $run" }
    }
}
```

Use `--offscreen` to compare [two scene sizes](#offscreen-geometry) with
both views active. Add `--csv` for 96 rows per run. Pair the two values of
`panels` by driver, run, case and block.

```powershell
foreach ($run in 1..3) {
    foreach ($driver in 'direct3d12', 'vulkan') {
        $env:SDL_GPU_DRIVER = $driver
        .\build\windows-release\test\fungl-scene-benchmark.exe --offscreen --csv > "build/offscreen-$driver-$run.csv"
        if ($LASTEXITCODE -ne 0) { throw "Offscreen benchmark failed for $driver on run $run" }
    }
}
```

## What changes between frames

The [workload](../test/benchmark/SceneWorkload.cpp) draws a single
`fungl::scene::Scene` to a 1024 × 512 `RenderTexture`. The left 512 × 512
pane shows the world at 1×. The two-view case adds a second submission of
the same scene at 2× in the right pane. Both cases clear the entire target.

Each of the 16 × 16 tiles contains four nested groups. The innermost group
holds 8 × 8 rectangles in painter order. A tile fills one 128-triangle
[snapshot page](../src/RenderSnapshot.cpp). Each motion alternates between
the displaced pose and the original pose, with all edits before either draw.

| Case | Work per frame |
| --- | --- |
| `first` | First submission of a fresh scene on a fresh target, including snapshot creation and initial uploads |
| `still` | Submit the unchanged scene again |
| `pan` | Move the camera center by one world unit in each active pane |
| `center` | Move one tile visible in both panes by one unit |
| `corner` | Move one tile outside the zoomed pane by one unit |
| `groups` | Move the outer group of each tile by four units, 256 edits |
| `nested` | Move each of the four groups in each tile by one unit, 1,024 edits |
| `batched` | Prepare the same 1,024 local transforms in the same order and apply them in one call |

The [runner](../test/benchmark/main.cpp) alternates which view count goes
first across eight paired blocks. Each half of a pair creates a scene and
target and waits for device setup to finish before timing the first frame.
It then runs the other cases in table order, each with 32 warmup frames
and 64 measured frames. Every warmup and measured block ends with a GPU
idle wait. The benchmark performs no readback in the timed loop.

- **Edit** covers camera or scene changes. **Record** covers clearing and
  submitting the scene, including any snapshot updates.
- **Display** covers CPU time in `display()`, including command recording,
  uploads, submission and any driver stalls.
- **Completed** measures wall time through the final GPU wait, divided by
  the frame count. This measures throughput with overlapping CPU and GPU
  work. The single-frame `first` case pays the full wait.
- **Uploads** counts vertex buffer copies. **Vertex bytes** sums the
  [actual copy sizes](../src/VertexBuffer.cpp), including gaps between
  merged ranges. These counters exclude texture transfers and buffer capacity.

## Metal results

Apple M4, macOS 26.5.1, Homebrew Clang 22.1.8, Release, SDL 3.5.3.
Three runs provided 24 paired blocks. Times are median microseconds per
frame across those blocks. The last column is the median of the 24 paired
differences. It can differ from the difference of the two medians.

| Case | Vertex bytes, 1 view | Vertex bytes, 2 views | Completed, 1 view | Completed, 2 views | Added time |
| --- | ---: | ---: | ---: | ---: | ---: |
| First | 3,145,728 | 6,291,456 | 2,197.9 | 2,665.7 | 455.2 |
| Still | 0 | 0 | 93.3 | 133.4 | 46.3 |
| Pan | 0 | 0 | 71.3 | 127.1 | 52.7 |
| Center | 12,288 | 24,576 | 98.4 | 136.6 | 23.1 |
| Corner | 12,288 | 24,576 | 94.8 | 113.9 | 20.8 |
| Groups | 3,145,728 | 6,291,456 | 430.3 | 498.6 | 68.7 |
| Nested | 3,145,728 | 6,291,456 | 777.0 | 831.2 | 54.3 |

Each view issued one draw and at most one upload per frame in every block.
Two-view edit time rose from 175.5 µs for groups to 525.9 µs for nested
edits. Recording took 196.3 and 190.4 µs respectively. Nested edits took
longer in all 24 pairs. Small timing differences deserve caution. For
example, the two-view still case had run medians from 113 to 140 µs.

## Windows results

AMD Ryzen 9 9950X3D, Radeon RX 9070 XT, Windows 11 Pro build 26300,
MSVC 19.51.36257, static Release, SDL 3.5.3, revision `778c519`.
SDL reported driver 32.0.32031.5009 for Direct3D 12 and AMD 26.12.1
(LLPC) for Vulkan. Both backends matched the Metal table's vertex byte
counts in every block. Each view issued one draw and at most one upload.

Each column reports microseconds per completed frame. For each backend,
the one-view and two-view columns give the median of 24 block means
across three runs. **Added** is the median of the 24 differences between
two views and one view, paired by run, case and block.

| Case | D3D12, 1 view | D3D12, 2 views | D3D12 added | Vulkan, 1 view | Vulkan, 2 views | Vulkan added |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| First | 5,053.0 | 6,560.1 | 1,576.2 | 4,994.3 | 6,240.7 | 1,119.6 |
| Still | 630.4 | 622.6 | −11.1 | 289.5 | 275.9 | −19.3 |
| Pan | 401.8 | 391.2 | −1.7 | 293.0 | 254.3 | −23.2 |
| Center | 352.1 | 364.6 | 8.3 | 263.8 | 309.7 | 47.0 |
| Corner | 343.6 | 415.7 | 55.8 | 319.5 | 298.3 | −7.8 |
| Groups | 667.3 | 787.2 | 135.7 | 597.8 | 692.1 | 92.5 |
| Nested | 1,360.8 | 1,480.2 | 125.7 | 1,337.0 | 1,408.3 | 102.2 |

The two-view nested case took longer than the groups case in all 24
pairs on each backend. Most of the extra time went into editing the
scene. The median paired increase in edit time was 729.0 µs on Direct3D 12
and 731.4 µs on Vulkan. Recording time changed by 1.1 µs and −0.9 µs,
respectively.

The small negative differences for still frames and camera motion varied
in sign across blocks. For example, the two-view still case had run
medians of 566–663 µs on Direct3D 12 and 257–298 µs on Vulkan. There is
no consistent evidence that adding a view speeds up these cases.

## Batched transforms

The `batched` case passes the same 1,024 local transforms as `nested` to
[`Scene::setTransforms`](scene-graph.md#batched-transforms). It stages each affected
subtree once and publishes only the final pose. Each rectangle therefore
receives one world transform update instead of four. The [scene design
notes](scene-graph.md#scene-storage-and-edits) cover validation and rollback.

We ran all eight cases together on the Windows machine above. The table
uses **only these new runs**, with three runs per backend and 24 blocks
per view count. Times are median microseconds per frame. Edit includes
filling the reusable batch buffer. Completed includes the final GPU wait.
Saved is the median of `nested` minus `batched` within each matching block.

| Backend | Views | Nested edit | Batched edit | Nested completed | Batched completed | Saved per frame |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Direct3D 12 | 1 | 1,047.2 | 302.8 | 1,427.4 | 679.0 | 750.9 |
| Direct3D 12 | 2 | 1,044.4 | 313.7 | 1,574.4 | 825.7 | 740.5 |
| Vulkan | 1 | 1,137.5 | 331.6 | 1,479.1 | 671.9 | 809.3 |
| Vulkan | 2 | 1,077.5 | 326.5 | 1,490.2 | 744.6 | 725.1 |

Batching reduced both edit time and completed frame time in every pair.
Both paths issued one draw and uploaded 3 MiB per view. In the two-view
case, batching saved 744.0 µs of edit time on Direct3D 12 and 761.6 µs
on Vulkan. The two panes matched the single outer-group motion pixel for
pixel on each backend.

When one outer transform already expresses the motion, `groups` remains
the cheaper way to edit this scene. The batch took an extra 26.0 µs of
edit time on Direct3D 12 and 23.5 µs on Vulkan in the two-view comparison.
Each batch clears a lookup table sized to the scene's slots and checks
each changed node's ancestors. The next experiment measures how much
overlap it takes to offset that work.

## Sparse and independent branches

**Use individual edits for independent branches when CPU time is the
priority.** On this scene they took less median edit time at every tested
tile count, even when all 256 tiles moved. With two levels moving per
tile, batching broke even at one tile and saved CPU time from two tiles
onward. With four levels it saved time even on one tile.

The [edit workload](../test/benchmark/SceneWorkload.cpp) keeps the scene
and both views fixed. It moves between 1 and 256 tiles, each containing
64 rectangles. Starting at the center tile (index 136), it steps by 157
modulo 256. This scatters the edits and visits every tile once at full
coverage. The earlier dense benchmark visits tiles in row order.

Each selected tile moves four pixels to the right and back. **One level**
moves just the outer group of each tile. These edits have disjoint subtrees.
**Two levels** move the outer group and its child by two pixels each.
**Four levels** move each group by one pixel. The final image is the same
at all three depths. Within a pair, both methods apply the same local
values to the same nodes in the same order.

Each run uses one scene and target. For every tile count and depth,
the two methods alternate going first over eight paired blocks. Each
method gets 32 warmup frames followed by 64 measured frames, ending at
the initial pose. Edit time includes filling the reusable batch buffer.
The CSV records execution order in `order`. Match rows by backend, run,
tile count, levels and block. Subtract `batched` from `individual` in each
pair before taking the median across three runs.

### Edit time

The table gives the **median CPU edit time saved by batching** in µs per
frame on the [Windows machine](#windows-results). Each column counts edited
levels per tile. Positive values favor batching. Negative values favor
individual calls. Each cell contains 24 pairs.

| Tiles | D3D12, 1 level | D3D12, 2 | D3D12, 4 | Vulkan, 1 level | Vulkan, 2 | Vulkan, 4 |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | −0.84 | 0.00 | +1.84 | −0.82 | +0.03 | +1.83 |
| 2 | −0.78 | +0.84 | +4.32 | −0.77 | +1.00 | +4.66 |
| 3 | −0.83 | +1.84 | +6.80 | −0.82 | +2.09 | +7.35 |
| 4 | −0.97 | +2.43 | +9.18 | −0.84 | +2.77 | +10.13 |
| 5 | −1.10 | +3.85 | +11.66 | −1.00 | +3.50 | +12.09 |
| 6 | −1.36 | +4.05 | +15.11 | −1.07 | +5.54 | +15.11 |
| 8 | −1.31 | +6.12 | +19.22 | −1.35 | +6.29 | +19.80 |
| 16 | −1.52 | +18.22 | +41.98 | −1.41 | +13.11 | +42.12 |
| 64 | −5.28 | +63.15 | +180.27 | −4.49 | +55.41 | +178.42 |
| 256 | −16.00 | +248.50 | +721.37 | −29.45 | +228.98 | +731.50 |

The closest case was a single parent and child. Batching won 12 of 24
pairs on Direct3D 12 and 13 on Vulkan. The sign changed with execution
order. For two parent-child pairs, batching won 23 and 20 pairs respectively.
For one four-level chain it won all 24 on both backends. Except for the
single parent and child, the median favored the same method in all three
runs and in both execution orders.

These counts depend on the size of the scene and its subtrees. Here each
extra moving ancestor means another visit to 64 leaves with individual
edits. Independent edits have no repeated visits to save. A batch still
provides [all-or-nothing updates](scene-graph.md#batched-transforms)
when the application needs that guarantee.

### Completed frame time

Sparse CPU savings did not consistently shorten the whole frame. For
64 tiles with four levels moving, batching saved about 180 µs of editing
on both backends. It finished the frame sooner in just 13 of 24 pairs on
Direct3D 12 and 12 on Vulkan. At 256 tiles and four levels it finished
sooner in every pair, saving a median 749.2 µs and 743.8 µs respectively.
Completed time includes overlapping CPU and GPU work and the final wait.

Draws, upload counts and vertex bytes matched within all 1,440 pairs.
One tile took two 12 KiB copies. The 64 scattered tiles took 62 copies
totaling 3,194,880 bytes across both views because the renderer
[combines nearby ranges](../src/VertexBuffer.cpp). All 256 tiles took
two copies totaling 6 MiB.

## Shared vertex uploads

Each layer still draws in painter order with its own camera, transform,
clip and view schedule. The [renderer](../src/TriangleRenderer.cpp) uses
the first submission of a snapshot as the source of vertices for every
view of that snapshot on the same target. For one or two layers it checks
snapshot identity directly. With more layers it sorts a reusable array
of indices to find matching snapshots without reordering the draws.

The [frame](../src/Frame.cpp) keeps the source index for window redraws
after releasing the CPU snapshot. A geometry edit between submissions
creates a separate snapshot, even when it preserves the layout. Those
revisions use different buffers. Each target still tracks its own
[resident revisions](retained-rendering.md#how-reuse-works).

### Comparison method

Use the [Windows Release build](#run-the-benchmark) and the same
`fungl-scene-benchmark --csv` workload for both versions. Build `f014c1f`
as the baseline and save its executable before rebuilding with sharing.
Run both executables with the same runtime DLLs. We used the Radeon RX
9070 XT and driver versions listed under [Windows results](#windows-results).
In each round, run the two versions consecutively on each backend, one
process at a time. The baseline ran first in rounds 1 and 4, and the
shared version ran first in rounds 2 and 3. Direct3D 12 ran first in odd
rounds and Vulkan in even rounds.

Match rows by backend, round, block, case and view count. Each comparison
has 32 pairs from four rounds of eight blocks. **Saved** is the median
of baseline minus shared `completed_us` within pairs. **Wins** counts
pairs where sharing completed the frame sooner. Completed time includes
the GPU wait at the end of each block. The first frame includes initial
resource creation and has no warmup.

### Vertex transfers

Both backends reported the same vertex copy counts and sizes in every
block. One view always used the same transfer size as two shared views.
The two-view case kept two draws in both builds.

| Case | Baseline copies | Shared copies | Baseline bytes | Shared bytes |
| --- | ---: | ---: | ---: | ---: |
| Still, pan | 0 | 0 | 0 | 0 |
| Center, corner | 2 | 1 | 24,576 | 12,288 |
| First, groups, nested, batched | 2 | 1 | 6,291,456 | 3,145,728 |

### Two-view completed frame time

Times are median µs per frame. Each wins column is out of 32 pairs.

| Case | D3D12 baseline | Shared | Saved | Wins | Vulkan baseline | Shared | Saved | Wins |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| First | 5,164.4 | 3,743.8 | +1,502.4 | 32 | 5,672.7 | 4,926.6 | +697.0 | 30 |
| Still | 487.6 | 462.3 | +30.0 | 24 | 52.7 | 52.6 | +0.3 | 17 |
| Pan | 282.8 | 279.2 | +4.6 | 19 | 94.1 | 93.5 | +1.1 | 18 |
| Center | 110.4 | 64.6 | +47.7 | 32 | 91.2 | 53.8 | +36.4 | 31 |
| Corner | 75.1 | 47.8 | +26.1 | 32 | 64.0 | 45.8 | +19.5 | 31 |
| Groups | 666.8 | 560.1 | +106.8 | 31 | 598.5 | 534.1 | +65.5 | 32 |
| Nested | 1,350.3 | 1,267.8 | +87.3 | 29 | 1,286.9 | 1,220.5 | +84.0 | 29 |
| Batched | 680.8 | 583.1 | +102.3 | 31 | 628.1 | 547.2 | +72.9 | 31 |

Sharing finished sooner in at least 29 of 32 pairs for every case with
uploads on both backends. The median favored sharing in every round for
those cases. For batched motion, most of the saving appeared in
`display()`, which includes recording copies and any driver stalls.
Both views still pay for drawing the geometry.

The one-view control had no transfer change. With batched edits, the
prototype was 8.8 µs slower on Direct3D 12 and 5.1 µs faster on Vulkan
by the paired median. Both differences changed sign with execution order.
Still and pan frames also varied across rounds. Neither case uploads
vertices, so their timing differences cannot be attributed to reduced
transfer size.

## Offscreen geometry

How much does extra geometry cost when it changes no visible pixels?
Both scenes start with two adjacent 512 × 512 panels. Each panel contains
the original 256 tiles. The large scene adds 14 panels outside both cameras
for the entire run. The renderer submits the complete scene in painter
order twice, once at 1× and once at 2×. Both views share the vertex buffer.

| Scene | World size | Tiles | Rectangles | Triangles per view | First upload |
| --- | ---: | ---: | ---: | ---: | ---: |
| Control | 1024 × 512 | 512 | 32,768 | 65,536 | 6 MiB |
| Large | 2048 × 2048 | 4,096 | 262,144 | 524,288 | 48 MiB |

At rest, the left camera covers 1/16 of the large scene and the right
camera covers 1/64. Both start centered on (256, 256). The first four
cases use the motions described [above](#what-changes-between-frames).
Two more cases exercise tiles outside both views.

- `hidden` moves a tile at (768, 256) one unit right and back on
  alternating frames. Both cameras stay home.
- `return` repeats four frames. Pan both cameras 512 units right, move
  the home tile while it is out of sight, return both cameras without
  editing, then restore the tile. Timing covers the full cycle and reports
  the mean per frame. The pixel test checks the first frame back separately.

### Offscreen results

The [Windows setup](#windows-results) used the shared-upload renderer at
`e08c92e` on the Radeon RX 9070 XT. Three runs per backend gave 24 paired
blocks per case, alternating which scene size went first. The table shows
median completed time in µs per frame. **Added** is the median of the
within-pair differences (large minus control). **Slower** counts pairs
where the large scene took longer.

| Case | D3D12 control | Large | Added | Slower | Vulkan control | Large | Added | Slower |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| First | 5,740.2 | 30,490.7 | +24,861.2 | 24 | 6,479.5 | 31,066.9 | +24,307.4 | 24 |
| Still | 509.7 | 557.6 | +37.4 | 17 | 60.4 | 173.7 | +115.1 | 24 |
| Pan | 294.4 | 306.0 | +8.4 | 18 | 102.9 | 113.7 | +12.2 | 22 |
| Center | 76.3 | 295.1 | +217.5 | 24 | 73.7 | 328.5 | +255.5 | 24 |
| Hidden | 52.6 | 193.1 | +139.9 | 24 | 59.0 | 178.4 | +120.8 | 24 |
| Return | 213.5 | 238.3 | +25.2 | 20 | 48.6 | 103.1 | +55.2 | 24 |

All 576 samples recorded two draws per frame. The first frame included
snapshot creation and one full upload. Recording alone accounted for
about 17 ms of the extra work on each backend. After that, still and pan
frames uploaded nothing. A visible or hidden edit copied one 12 KiB page
on both scene sizes. The return cycle copied two pages over four frames,
averaging 6 KiB per frame.

The large scene took longer in every pair for both kinds of single-tile
edit. For those edits, the median paired differences in edit and record
time were each under 0.3 µs. Most of the increase appeared in `display()`,
which can include driver stalls. The benchmark measures throughput and
cannot isolate GPU vertex processing time.

Compare scene sizes within each case because the cases run in a fixed
order. Camera pans showed the smallest increase on both backends. The
large scene still took longer at the median in all three runs and in
both execution orders for every case.

## Per-view culling

The [prototype](../src/PageCulling.cpp) caches a bounding box for each
128-triangle page alongside the shared vertex buffer. A fresh upload
builds all boxes. Later uploads refresh the changed pages, including
those outside both views. Each camera tests the boxes against its own
scissor rectangle and draws contiguous runs of visible pages in painter
order. A partially visible page stays in the draw.

This experiment targets untextured retained geometry with a single
axis-aligned transform and an explicit clip per submission. It requires
positive scales and a one-to-one mapping between target units and pixels.
The [renderer](../src/TriangleRenderer.cpp) falls back to the full draw
for nested view schedules, fitted layouts and other unsupported cases.
The default build leaves the prototype off.

At rest, the full renderer draws twice, submitting 131,072 triangles
across the two views of the control or 1,048,576 for the large scene.
Culling submits 40,960 triangles for either scene. The left camera sees
256 consecutive pages. The zoomed camera sees eight rows of eight pages,
each separated from the next by offscreen tiles. That takes nine draws
in total. Panning one unit reveals the first column of the next panel,
so the draw count alternates between 24 and nine.

### Reproduce the comparison

Use the [Windows Release setup](#run-the-benchmark). Save both executables
beside the same runtime DLLs. The following commands leave the build
directory configured with the default renderer.

```powershell
$dir = 'build/windows-release/test'
foreach ($mode in 'ON', 'OFF') {
    cmake --preset windows-release "-DBUILD_ENABLE_PAGE_CULLING=$mode"
    if ($LASTEXITCODE -ne 0) { throw "Configure failed for $mode" }
    cmake --build --preset windows-release --target fungl-scene-benchmark fungl-tests
    if ($LASTEXITCODE -ne 0) { throw "Build failed for $mode" }
    Copy-Item "$dir/fungl-scene-benchmark.exe" "$dir/scene-$mode.exe"
}
foreach ($round in 1..4) {
    $drivers = if ($round -le 2) { 'direct3d12', 'vulkan' } else { 'vulkan', 'direct3d12' }
    $modes = if ($round -in 1, 4) { 'OFF', 'ON' } else { 'ON', 'OFF' }
    foreach ($driver in $drivers) {
        $env:SDL_GPU_DRIVER = $driver
        foreach ($mode in $modes) {
            & "$dir/scene-$mode.exe" --offscreen --csv > "build/$driver-$round-$mode.csv"
            if ($LASTEXITCODE -ne 0) { throw "Benchmark failed for $driver, $round, $mode" }
        }
    }
}
```

### Culling results

Both builds used the same [two scene sizes](#offscreen-geometry), Radeon
RX 9070 XT and [Windows drivers](#windows-results). Match rows by driver,
round, block, panel count and case. Each comparison has 32 pairs. The
tables give median completed time in µs per frame, including bounds
updates, visibility tests, draw submission and the final GPU wait per
block. **Saved** is the median of full minus culled time within pairs.
**Wins** counts pairs where culling was faster.

#### Control, 1024 × 512

| Case | D3D12 full | Culled | Saved | Wins | Vulkan full | Culled | Saved | Wins |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| First | 5,378.8 | 5,272.4 | +33.7 | 17 | 6,412.5 | 6,569.6 | -170.7 | 13 |
| Still | 534.5 | 459.7 | +75.6 | 28 | 96.3 | 48.7 | +45.8 | 30 |
| Pan | 280.1 | 281.5 | -1.3 | 14 | 58.0 | 91.0 | +10.0 | 23 |
| Center | 69.8 | 64.1 | +10.7 | 26 | 65.7 | 61.5 | +5.1 | 26 |
| Hidden | 49.4 | 44.9 | +5.6 | 30 | 57.3 | 45.4 | +12.5 | 31 |
| Return | 201.6 | 195.1 | +8.4 | 23 | 50.1 | 37.9 | +12.7 | 30 |

#### Large scene, 2048 × 2048

| Case | D3D12 full | Culled | Saved | Wins | Vulkan full | Culled | Saved | Wins |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| First | 29,948.0 | 33,348.8 | -3,322.2 | 1 | 30,197.5 | 33,388.8 | -3,149.9 | 1 |
| Still | 539.7 | 459.6 | +80.4 | 32 | 172.2 | 45.4 | +127.9 | 32 |
| Pan | 294.2 | 214.6 | +70.5 | 23 | 118.9 | 40.3 | +76.3 | 32 |
| Center | 284.3 | 165.7 | +136.4 | 32 | 316.5 | 235.4 | +93.7 | 32 |
| Hidden | 185.3 | 87.8 | +100.5 | 31 | 170.2 | 133.6 | +38.5 | 29 |
| Return | 224.9 | 113.8 | +109.1 | 31 | 101.2 | 77.4 | +23.4 | 32 |

Culling saved time at the median in all five warm cases on the large
scene. A visible edit finished sooner in all 32 pairs on each backend.
The first frame, which builds bounds for 4,096 pages, took longer in
31 of 32 pairs on each. Every upload count and byte count matched the
full renderer across all 768 pairs. Culling changes which ranges the GPU
draws after the upload.

The control showed smaller savings for edits and inconsistent results
for camera motion. In particular, Vulkan pan times shifted between rounds.
The median paired saving was positive even though the two separate
medians favored the full renderer. The sign also changed with build
order. On the large scene, the Direct3D 12 pan saving ranged from
−6.1 to +146.4 µs across the four round medians.

For a long-lived scene with many offscreen tiles, the savings on repeated
frames can outweigh the initial cost. These scenes group nearby cells on
the same page. With scattered geometry a page can span most of the view
even when few of its triangles are visible. This comparison does not
establish a general benefit for those layouts.

## Correctness checks

The [scene regression](../test/SceneRendering.test.cpp) compares two
overlapping layers with a flat reference through camera motion and nested
edits. It checks for two draws and a single upload when geometry changes.
The [workload tests](../test/SceneWorkload.test.cpp) compare captured pixels
when another scene and an immediate overlay separate two views. A later
draw of a new revision must preserve both earlier views. The tests also
change the layer count and order on subsequent frames. They check page sizes
and visible panes for sparse edits. For one and three scattered tiles they
check which tile centers change and compare both panes pixel for pixel
against the single-level motion at every depth, including the return to
the initial pose. For dense motion, they compare pixels
from `RenderTexture::capture()` after moving, repeating and restoring a pose.
They also check that opposing edits cancel until the parent moves again.
The [scene tests](../test/Scene.test.cpp) use node queries to check the final
pose and rollback on invalid input or overflow. The [allocation tests](../test/SceneAllocation.test.cpp)
retry the same batch after an allocation failure.

The offscreen test compares captures of both panes against the smaller
scene through camera moves, edits and resets. A separate immediate drawing
checks an opaque red cell between a green background and a translucent
blue foreground. Moving the cell reveals green under blue. A hidden edit
leaves the current image unchanged and becomes visible when the cameras
move. On the first frame back, both panes must match the result of editing
the home tile in full view, pixel for pixel.

Another test starts with two full pages and a partial last page outside
both cameras. It moves the geometry through fixed 1× and 2× views, checking
each pixel as cells enter, leave and reappear at the clipped edges.

Run the checks with the matching unit and GPU presets after building
`fungl-tests` and `fungl-allocation-tests`, filtering with
`-R 'UNIT_Scene(Allocation)?\.TransformBatch'` and
`-R 'GPU_(Scene\.TwoViewsReuse|SceneWorkload\.)'`, respectively.
