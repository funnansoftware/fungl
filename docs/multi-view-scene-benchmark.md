# One scene, two views

The second view reused its own geometry on unchanged frames and during
camera motion. When geometry changed, **both views uploaded the same
vertices**. Moving one tile cost 12 KiB per view. Moving all 16,384
rectangles cost 3 MiB per view.

With two views, moving four nested groups per tile instead of applying the
same motion once per tile added **711.5 µs per completed frame on Direct3D 12**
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

## What to investigate next

1. **Shared uploads.** A second view adds a full copy of every changed
   range. A shared buffer could save 3 MiB per dense frame here. The
   measured time also includes a second draw and different pixel coverage,
   so it cannot predict the speedup from sharing alone.
2. **Culling.** The corner edit changed only the left image but still
   uploaded a page to each view. Test a scene with much more offscreen
   geometry before adding visibility tracking. Keep painter order and
   validate a returning tile when the camera moves.

## Correctness checks

The [scene regression](../test/SceneRendering.test.cpp) compares two
overlapping layers with a flat reference through camera motion and nested
edits. The [workload tests](../test/SceneWorkload.test.cpp) check page sizes
and visible panes for sparse edits. For one and three scattered tiles they
check which tile centers change and compare both panes pixel for pixel
against the single-level motion at every depth, including the return to
the initial pose. For dense motion, they compare pixels
from `RenderTexture::capture()` after moving, repeating and restoring a pose.
They also check that opposing edits cancel until the parent moves again.
The [scene tests](../test/Scene.test.cpp) use node queries to check the final
pose and rollback on invalid input or overflow. The [allocation tests](../test/SceneAllocation.test.cpp)
retry the same batch after an allocation failure.

Run the checks with the matching unit and GPU presets after building
`fungl-tests` and `fungl-allocation-tests`, filtering with
`-R 'UNIT_Scene(Allocation)?\.TransformBatch'` and
`-R 'GPU_(Scene\.TwoViewsReuse|SceneWorkload\.)'`, respectively.
