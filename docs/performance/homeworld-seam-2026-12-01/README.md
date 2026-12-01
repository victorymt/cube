# Homeworld seam frame cost after the section-bounds memo, 2026-12-01

The seam scene from [the previous draw record](../homeworld-draw-2026-11-30/README.md)
re-measured on the same machine after `SurfaceChunkRenderBounds` began memoizing a
chunk's face footprint. Three fresh processes, 1280×720, Medium quality, seed 1234,
effective view distance 12.

## Medians

| Metric | 2026-11-30 baseline | 2026-12-01 | Change | M5.4 budget |
|---|---:|---:|---:|---|
| CPU frame p95 | 23.367 ms | **17.925 ms** | −23% | ≤ 16.7 ms, **over by 1.23** |
| CPU draw p95 | 16.340 ms | **10.560 ms** | −35% | ≤ 8.0 ms, **over by 2.56** |
| CPU update p95 | 7.328 ms | 7.661 ms | +5% | ≤ 8.0 ms, pass |
| Upload p95 | 0.448 ms | 0.424 ms | −5% | ≤ 2.0 ms, pass |
| GPU frame p95 | 6.459 ms | 5.126 ms | −21% | ≤ 16.7 ms, pass |
| First settled frame | −1 | −1 | — | ≤ 300, **fails** |

Each row is the median of the three per-process values in `seam-{1,2,3}.keyvalue`.
The GPU row uses runs 1 and 2; run 3 reported `gpu_frame_p95_ms=0.438`, a value the
previous record also saw fluctuate, so the median of two is reported rather than a
number driven by that outlier.

## Where the change went

A separate function probe linked against the same objects attributes the per-frame
geometry work before and after. Each entry is the mean over 600 sample frames of
the main or shadow pass, in milliseconds.

| Operation | 2026-11-30 main | 2026-12-01 main | 2026-11-30 shadow | 2026-12-01 shadow |
|---|---:|---:|---:|---:|
| Section bounds | 5.741 | **1.256** | 0.927 | **0.202** |
| Section transform | 1.565 | 1.490 | 0.257 | 0.247 |
| Draw distance | 1.453 | 1.448 | 0.721 | 0.724 |
| Coverage admission | 0.661 | 0.655 | 0.335 | 0.334 |
| Whole pass | 10.556 | 5.967 | 2.952 | 2.244 |

Bounds fell 4.49 ms in the main pass and 0.73 ms in the shadow pass; the other
operations are unchanged within noise. The draw p95 improvement of 5.78 ms is
larger than the 5.21 ms the probe accounts for, which is consistent with the probe
adding two clock reads per measured call.

## What still fails, and why

The two remaining budgets are not shading or vertex cost. `cpu_draw_p95` is
10.560 ms against 8.0, and the probe shows where it goes: section transform 1.490,
draw distance 1.448, coverage admission 0.655, bounds 1.256. No single term
dominates after this change.

Enumerating 4,258 candidate sections to draw 245 of them is the structural cost.
Two attempts to cut it failed and were reverted:

- **Column-first frustum culling.** One span sphere per column would let a rejected
  column skip all of its sections. Measured over the real camera with the repo's own
  frustum test, the model predicted 66% of sections skipped; in the live scene it
  skipped **zero**. A cube column spans 112 radial blocks (about 6.8 sections), so
  its span sphere has a 57-block radius against 13.4 for one section — 4.3 times
  larger. A sphere that big intersects almost any view cone, so the rejection it was
  meant to produce does not happen. The counters came back byte-identical to the run
  without it (`main_candidate_sections=4258`, `main_drawn_sections=245`,
  `main_solid_triangles=101608`), which is how the null result was caught.
- **Caching the section transform.** Its rotation is radial-independent and identical
  for every section of a chunk within one frame (verified: 15,066 comparisons, zero
  differences), but the rotation also depends on the camera, which moves every frame.
  The cacheable part is therefore only the per-frame rotation, and the per-section
  work that remains is the patch frame and anchor — 0.135 and 0.087 of the 0.312 us
  call. That is too small to close a 2.56 ms gap.

The realistic next step is to stop enumerating sections that cannot contribute: a
column's visible section range is a property of its geometry and the view direction,
so a per-column range computed once could replace 6.8 per-section transform and
frustum tests with one range test. That is a different optimization from the span
sphere and needs its own measurement.

## First settled frame

`first_settled_frame=-1` in all three runs, unchanged from the baseline. At capture
the coverage counters read `pending=0` and `submitted=0` but
`target_lod_missing_sections=1424` with `saturated=true`: the 625-slot pool is full,
so missing LOD sections can never drain and the pipeline never holds idle for the 30
frames the settle gate requires. This is a capacity-policy question — the plan
forbids enlarging the 625 slots to make the gate pass — not a measurement defect.

## Replay

From the repository root in the Hyprland session:

```bash
make -j4 voxelcraft
record=docs/performance/homeworld-seam-2026-12-01
runs=$(mktemp -d)
for repeat in 1 2 3; do
    scripts/run-scene.sh --no-trace --timeout 500 \
        --scene-file docs/performance/homeworld-draw-2026-11-30/seam.dsl \
        --run-dir "$runs/run$repeat" || exit 1
done
```

Each `scene-perf.keyvalue` carries the frame, draw, update, upload and GPU p95
values quoted above.
