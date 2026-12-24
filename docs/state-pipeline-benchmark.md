# Mutable render state and shader switching

This experiment used an early mutable guard. The [current API](push-state-plan.md)
takes a state value and offers a separate `RenderScope` guard. See the
[stack benchmark](state-stack-benchmark.md) for measurements of that API.

**Original recommendation.** Use a mutable scope for a camera, a scene or a group of objects.
Keep the explicit draw overload available for hot loops.
The scoped prototype added 13–15 ns to record a single
retained scene. With 2,048 objects, creating a guard per object added about 25 µs compared with
editing one guard, even when the counts of GPU commands matched.

The larger cost was changing the active shader on every object. In the cached version, the same
2,048 rectangles took 99 µs on D3D12 and 102 µs on Vulkan in 64 shader groups, versus 461 µs
and 485 µs with a shader change on each rectangle. Group consecutive compatible draws when
their ordering permits. Preserve submission order for overlapping, blended content.

## What changed

| Candidate | Application code | Pipeline binding lifetime |
| --- | --- | --- |
| Explicit | Pass a resolved `RenderState` to `draw` | One batch |
| Scoped | Edit the guard returned by `window.pushState()` | One batch |
| Cached | Same mutable guard, same executable as scoped | Entire render pass |

All three reuse two prebuilt fill pipelines and track transforms, scissors and fragment
parameters across a pass. The cache changes only how long the renderer remembers the last bound
pipeline. An explicit API could use the same optimization. The explicit control extends the
[earlier prototype](viewport-benchmark.md) with shader state. The public library is unchanged.

The scoped version of the nested workload looks like this. The prototype uses a Boolean to
select a second compiled fragment shader. It swaps red and blue. Both shaders multiply RGB by
the intensity uniform and preserve alpha.

```cpp
{
    auto game = window.pushState();
    game.viewport = field;

    auto world = window.pushState();
    world.camera = pose;
    window.draw(scene);

    {
        auto effect = window.pushState();
        effect.flash = true;
        effect.intensity = 0.5F;
        window.draw(marker);
    }

    window.draw(restored);
}

window.draw(hud);
```

A guard inherits the active fields. Its destructor restores the previous guard. Each draw
captures the current values, so editing a scope can submit the same scene to two panes with
different cameras and shaders. The explicit version computes the viewport × camera transform
once per view. The scoped version resolves it on each draw. It uses a linked guard with shared
ownership of the surface and no heap allocation per push.

## Work recorded

These are SDL calls per frame. The explicit and scoped versions had matching counts in every
workload. The cached version changed only the number of pipeline binds. Every timed frame used
one render pass and created zero pipelines.

| Workload | GPU draws | Pipeline binds, batch → pass | Fragment uniform pushes | Vertex upload |
| --- | ---: | ---: | ---: | ---: |
| Fitted retained scene | 1 | 1 → 1 | 1 | 0 |
| Nested effect, restoration and HUD | 4 | 4 → 3 | 3 | 192 B |
| Same scene in two panes | 2 | 2 → 2 | 2 | 0 |
| 64 layers, one shader | 64 | 64 → 1 | 1 | 0 |
| 64 layers, varying intensity | 64 | 64 → 1 | 64 | 0 |
| 64 layers, alternating shaders | 64 | 64 → 64 | 1 | 0 |
| Inherited effects, 64 leaves | 64 | 64 → 4 | 16 | 0 |
| 2,048 identical or empty scopes | 1 | 1 → 1 | 1 | 384 KiB |
| Intensity per object | 2,048 | 1 → 1 | 2,048 | 384 KiB |
| Shader per object | 2,048 | 2,048 → 2,048 | 1 | 384 KiB |

Switching between two real pipelines cost more than updating one uniform with the same number
of draws. With 2,048 ranges and one mutable scope, the cached version took a paired **278 µs
more on D3D12 and 294 µs more on Vulkan** for the shader workload. This includes the different
shader work and the parameter update path. It does not isolate the latency of one driver call.
The effects intentionally differ in color. A uniform per object still split the batch in this
implementation.

## Cost of the API

Median paired increase in CPU recording time for scoped versus explicit. Each row compares the
same scene and submission order within each seed.

| Workload | D3D12 | Vulkan |
| --- | ---: | ---: |
| Fitted scene, 16,384 retained rectangles | +0.013 µs | +0.015 µs |
| Nested viewport, camera, effect and HUD | +0.042 µs | +0.033 µs |
| Draw the scene twice with edits between draws | +0.019 µs | +0.013 µs |
| Inherited effects, 64 retained leaves | +0.398 µs | +0.324 µs |
| 16,384 plain immediate calls, no guard | +2.54 µs | +5.89 µs |
| 2,048 immediate calls under one fixed view | +3.35 µs | +2.77 µs |
| 2,048 identical scopes, one per object | +23.10 µs | +20.95 µs |

The plain draw path checked for an active scope. Its CPU recording time rose by 1.3% on D3D12
and 3.0% on Vulkan. For the nested case, completed time changed by +0.7% and +0.01%
respectively.

Within the scoped executable, opening a child guard for each shader group instead of editing
one active guard added **1.05 / 0.97 µs** to record 64 groups and **25.09 / 25.20 µs** for
2,048 groups on D3D12 / Vulkan. All 12 pairs on each backend were slower in both comparisons.
The latter works out to about 12 ns per extra guard. Empty and identical scopes still coalesced
to one GPU draw.

The application-side tree inherited a shader per branch and intensity per subgroup. The 4 × 4 ×
4 traversal cost about 0.20 µs more CPU time than a flat loop using the same scoped executable.
The built-in `Scene` supplied the retained scene in the single-view, nested and dual-view
workloads. Its internal traversal was unchanged.

## Does remembering the bound pipeline help?

The main sweep gave mixed results on D3D12. For example, tracking the pipeline across 64
varying-intensity layers took 6.5% longer in paired completed time on D3D12 and 5.3% less on
Vulkan. To check that result we ran longer comparisons inside one process per backend and seed,
using the same scoped binary for both binding lifetimes in each run.

For each of five workloads we warmed up for 1,024 frames and alternated the order of 16
adjacent pairs of 2,048-frame blocks. The first three shuffled orders all put the tree first.
The fourth deliberately put it last. The table shows the pooled medians in µs per completed
frame, the median paired change, how often the cache was faster and the four individual
median changes. A positive change means the cache was slower. The 64 pairs per row share
four processes.

| Backend | Workload | Scoped | Cached | Δ µs | Δ % | Faster | Change by run |
| --- | --- | ---: | ---: | ---: | ---: | ---: | --- |
| D3D12 | 64 layers, one shader | 39.2 | 42.1 | +1.87 | +4.8% | 14/64 | -7.7% / +5.2% / +4.4% / +11.8% |
| D3D12 | 64 layers, varying intensity | 38.7 | 38.6 | +0.37 | +1.0% | 21/64 | -5.2% / +3.0% / +1.4% / +1.0% |
| D3D12 | Inherited effects, 64 leaves | 38.8 | 42.1 | +3.44 | +9.2% | 9/64 | +15.3% / +14.0% / +9.2% / +0.4% |
| D3D12 | 64 layers, alternating shaders | 43.2 | 43.2 | +0.08 | +0.2% | 28/64 | +3.9% / +0.6% / -1.1% / -0.5% |
| D3D12 | Nested effect and HUD | 51.2 | 51.2 | +0.03 | +0.1% | 29/64 | -1.0% / -0.1% / +0.3% / +0.1% |
| Vulkan | 64 layers, one shader | 52.9 | 39.5 | -12.60 | -23.5% | 64/64 | -27.0% / -23.8% / -22.6% / -20.9% |
| Vulkan | 64 layers, varying intensity | 54.1 | 40.6 | -12.87 | -24.7% | 64/64 | -25.6% / -24.7% / -24.7% / -16.9% |
| Vulkan | Inherited effects, 64 leaves | 51.5 | 39.5 | -12.61 | -24.4% | 64/64 | -20.6% / -23.6% / -23.6% / -26.6% |
| Vulkan | 64 layers, alternating shaders | 58.8 | 58.6 | -0.16 | -0.3% | 36/64 | -0.3% / -0.6% / -0.5% / +0.6% |
| Vulkan | Nested effect and HUD | 56.5 | 56.3 | -0.30 | -0.5% | 42/64 | -0.6% / -0.6% / -0.3% / -0.5% |

**The binding cache is a separate renderer decision.** On this machine the cache helped Vulkan
whenever many retained layers reused the same pipeline. The 64-layer and tree cases saved 12–13
µs per frame in the longer runs. All three improved in every pair. The alternating-shader
control kept 64 binds and changed by less than 1% overall.

**D3D12 results varied with workload order.** The tree took 9–15% longer with the cache in
the first three runs. When it ran last, that difference shrank to 0.4%. The single-shader
layers moved to first place in that run and took 11.8% longer. The single-shader and
varying-intensity results also changed direction across runs. These data cannot separate
startup, driver and hardware effects. I would keep per-batch tracking on D3D12 and try
pass-wide tracking on Vulkan as an internal optimization. One GPU is too little evidence
for a universal backend policy.

## Main sweep, completed microseconds per frame

Each column is the median of 12 process medians. The paired differences in the text compare
runs with the same seed. They can differ from subtracting the displayed columns. Short blocks
were sensitive to launch and workload order, especially the D3D12 tree case. Use the longer
comparison above to evaluate binding lifetime.

| Workload | D3D12 explicit | Scoped | Cached | Vulkan explicit | Scoped | Cached |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Fitted scene | 73.8 | 74.6 | 74.3 | 49.6 | 49.7 | 50.1 |
| Nested effect and HUD | 51.8 | 52.8 | 51.1 | 53.4 | 52.6 | 53.4 |
| Same scene, two views | 84.8 | 82.3 | 80.7 | 58.3 | 57.8 | 57.7 |
| 64 layers, one shader | 37.7 | 37.4 | 38.6 | 37.6 | 38.0 | 36.5 |
| 64 layers, varying intensity | 36.5 | 36.5 | 38.9 | 37.2 | 38.5 | 36.1 |
| 64 layers, alternating shaders | 38.0 | 38.4 | 38.6 | 50.8 | 50.2 | 50.0 |
| Inherited effects, 64 leaves | 37.8 | 38.3 | 51.7 | 38.4 | 39.1 | 36.8 |
| Same leaves, flat loop | 37.7 | 36.8 | 38.9 | 37.8 | 38.9 | 36.3 |
| 16,384 plain draws | 324.8 | 327.4 | 328.9 | 333.1 | 336.6 | 335.2 |
| 2,048 objects, constant state | 84.2 | 88.0 | 88.3 | 86.3 | 88.5 | 90.5 |
| 2,048 empty scopes | 83.7 | 111.5 | 109.3 | 86.7 | 113.2 | 112.3 |
| 2,048 identical scopes | 90.3 | 111.4 | 111.2 | 93.5 | 113.9 | 115.8 |
| 64 intensity groups | 87.2 | 89.7 | 91.5 | 88.7 | 91.3 | 93.0 |
| 64 shader groups, one scope | 95.9 | 98.0 | 99.3 | 98.0 | 100.3 | 102.1 |
| 64 shader groups, new scopes | 96.1 | 100.3 | 98.8 | 97.8 | 102.2 | 102.8 |
| Intensity per object | 176.7 | 183.3 | 179.6 | 185.8 | 190.9 | 188.6 |
| Shader per object, one scope | 462.1 | 460.2 | 460.7 | 466.0 | 489.9 | 484.6 |
| Shader per object, new scopes | 465.0 | 486.1 | 487.4 | 463.0 | 517.2 | 508.9 |

## Validation and reproduction

- Windows x64, Ryzen 9 9950X3D, Radeon RX 9070 XT, MSVC 19.51 Release. SDL reported version
  3005003, D3D12 driver 32.0.32031.5009 and Vulkan driver 2.0.424. Each backend rendered to a
  1280 × 720 BGRA8 offscreen target without waiting for a refresh.
- The main sweep used 12 matched triplets per backend. All six process orders occurred twice.
  The seed shuffled workload order identically within each triplet. Each case used 32 warmup
  frames and five blocks of 32, 64 or 256 frames. That totals 933,120 timed frames. The longer
  cache experiment added 2,621,440 timed frames.
- Recording includes clearing and drawing. Submission measures `display()` including uploads,
  command encoding, submission and driver stalls. Completed time is elapsed wall time including
  both phases and a GPU idle wait amortized over each block. No hardware GPU timestamps were
  collected.
- A separate validation run captured both phases of the 18 workloads and a fixture with 21
  known pixel values per variant and backend. All 148 comparisons to explicit state on the same
  backend were byte-identical, with maximum, mean absolute and RMS channel errors of zero. The
  37 reference frames were also identical across backends. Additional checks verified that
  shader selection visibly changed the intended renders, that equivalent traversals agreed, and
  that the nested override restored the previous state.
- The prototype covers solid rectangle fills, two compiled shaders, a single intensity
  parameter and transform-based fitted views with scissoring. Custom shader resource layouts,
  textures, text, post-processing, display presentation, other GPUs and WebGPU were outside the
  experiment. The tests exercise the cost of using the API. They do not settle the semantics of
  combining an explicit shader override with an active guard.
- The isolated source and reproduction commands are in `build/state-pipeline/README.md` in the
  local benchmark bundle. The main `summary.csv` files include CPU recording, submission,
  completion, paired changes, counts and uploads. `results/cache-summary.csv` covers the
  sustained comparison. Run `python -X utf8 -B tables.py` and `python -X utf8 -B aggregate.py`
  there to regenerate the tables.
