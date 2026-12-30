# One scene, two views

The second view reused its own geometry on unchanged frames and during
camera motion. When geometry changed, **both views uploaded the same
vertices**. Moving one tile cost 12 KiB per view. Moving all 16,384
rectangles cost 3 MiB per view.

With two views, moving four nested groups per tile instead of applying the
same motion once per tile added **711.5 µs per completed frame on Direct3D 12**
and **713.6 µs on Vulkan**. The [Metal run](#metal-results) on a different
machine measured 331 µs. On each backend, both paths produced identical
pixels and uploaded 6 MiB per frame.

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

The default output gives medians. `--csv` writes the 112 individual
block results to standard output, including the actual driver. Each row
reports per-frame means. Pair rows by case and block within a run.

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

## What to investigate next

1. **Repeated edits.** Where the final pose is known, apply it once.
   [Scene edits](../src/scene/Scene.cpp) currently revisit descendants
   after each parent change. A batch prototype would be worth testing
   for applications that need independent edits at several levels.
2. **Shared uploads.** A second view adds a full copy of every changed
   range. A shared buffer could save 3 MiB per dense frame here. The
   measured time also includes a second draw and different pixel coverage,
   so it cannot predict the speedup from sharing alone.
3. **Culling.** The corner edit changed only the left image but still
   uploaded a page to each view. Test a scene with much more offscreen
   geometry before adding visibility tracking. Keep painter order and
   validate a returning tile when the camera moves.

The [scene regression](../test/SceneRendering.test.cpp) compares two
overlapping layers with a flat reference through camera motion and nested
edits. The [workload tests](../test/SceneWorkload.test.cpp) check page
sizes, visible panes, restoration and identical final pixels for the two
dense motions. Run them with the matching GPU preset after building
`fungl-tests` and `fungl-allocation-tests`, filtering with
`-R 'GPU_(Scene\.TwoViewsReuse|SceneWorkload\.)'`. All three tests passed
on both Direct3D 12 and Vulkan.
