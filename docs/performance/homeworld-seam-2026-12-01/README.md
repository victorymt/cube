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
  column skip all of its sections. The main-pass half works: `main_candidate_sections`
  fell from 4,258 to 3,082, so 1,176 section tests (27.6%) were skipped before reaching
  the per-section transform, bounds and frustum work. The shadow-pass half does not:
  its span test rejected **zero** columns, visible as `shadow_candidate_sections`
  staying at exactly 1,365 with `shadow_frustum_culled_sections` at 137. The reason is
  arithmetic: the shadow pass keeps only columns within its `shadowChunkRadius` of 7
  chunks, about 112 blocks, and its visibility test accepts anything within
  `WORLD_SHADOW_SPAN`/2 of the shadow target plus the sphere radius, which here is
  64 + 57 = 121 blocks. Every column that reaches the test is already inside it, so a
  column-level test there cannot reject anything by construction, and the pass still
  pays a span-bounds computation per column to learn that.

  Why only 27.6% and not more: the columns are tall. `main_candidate_sections` of
  4,258 over `chunks.active_chunks` of 625 is 6.81 sections per column, and section
  level culling rejects 87.7% of sections. Folding 6.81 sections into one sphere grows
  its radius from 13.4 to about 57 blocks, 4.3 times, because this chunk covers 109
  radial blocks. A sphere that large clears the view cone for most columns even when
  most of its sections are off screen, so the column test can only reach a fraction of
  the section-level reject rate.

  The combined change was reverted because the two halves cancelled in the stage
  means: `world_main` 5.324 against a 5.608 baseline, `shadow` 4.928 against 4.667.
  Those deltas, 0.284 ms better and 0.261 ms worse, are about 1.5 times the baseline's
  own run-to-run range (0.181 and 0.279 ms over three runs), so they are suggestive
  and not established. What the counters do establish is the direction: the main pass
  dropped 1,176 section tests and the shadow pass dropped none. Retrying the column
  test in the main pass alone, with three fresh processes, is the cheap open thread.
  Draw p95 itself did not move — 10.436 and 10.577 with the change against 10.436,
  10.586 and 10.560 without — so even a confirmed 0.28 ms leaves the 2.56 ms gap.
- **Caching the section transform.** Its rotation is radial-independent and identical
  for every section of a chunk within one frame (verified: 15,066 comparisons, zero
  differences), but the rotation also depends on the camera, which moves every frame.
  The cacheable part is therefore only the per-frame rotation, and the per-section
  work that remains is the patch frame and anchor — 0.135 and 0.087 of the 0.312 us
  call. That is too small to close a 2.56 ms gap.

## What the two experiments establish for the next attempt

The column test's main-pass half is the cheapest open thread, and it is unmeasured in
isolation: the combined run gave back in the shadow pass what it won in the main pass.
Running it in the main pass alone against three fresh processes would settle whether
column-first rejection is worth keeping there. The record does not claim it is — a
confirmed 0.28 ms still leaves 2.28 ms of the draw gap.

The transform cache is not worth another attempt on this evidence. The cacheable
rotation is per-frame, and what remains per section is 0.222 of a 0.312 us call.
Against a 2.56 ms draw gap that is a rounding error, and proving it costs a full
three-run measurement.

Before either, the numbers say where the remaining 10.560 ms of draw goes and none of
it is a single hot function: transform 1.490, draw distance 1.448, bounds 1.256 and
coverage admission 0.655 in the main pass, with the stage record putting the shadow
pass between 4.52 and 5.00. The unsettled question is whether the 4,258-to-245 ratio
is the real target at all, or whether the draw stage is bound by something the
geometry probe does not wrap. Answering that needs a probe that walks the draw stage
rather than the four geometry operations inside it.

## Corrections to the first version of this record

The record was written before it was checked. Checking it took four passes, and the
first two corrections were themselves wrong, which is worth recording because the
mistake was the same each time: trusting a derived number over a directly counted one.
A review of the probe driver built to stop that mistake found the driver reading the
scene's address in the wrong field order, which is what settled the last pass.

What the first version got wrong: it reported the column test as having skipped zero
sections everywhere, and cited counters "byte-identical to the run without it". That
observation came from the second run, after an edit folded the span-rejected sections
into the candidate total, which erased the evidence. The first run holds the real
number: `main_candidate_sections=3082` against 4,258, so 1,176 sections were skipped.
The shadow pass is the half that skipped nothing.

What the first version got right, and the first correction wrongly retracted: columns
really do average 6.8 sections, and the span sphere really is about 4.3 times the
radius of one section. The retraction said 3.52 sections and 1.9 to 2.4 times, based on
a probe that divided map coordinates by 16 and so never sampled the seam at all. The
tall figure is the one to trust, and it rests on direct counts: `main_candidate_sections`
of 4,258 over `chunks.active_chunks` of 625, with zero admission and zero distance
culls ahead of it, is 6.81 sections per column, and the shadow counters independently
give 1,365 over the 197 columns that survive its distance cull, which is 6.93.

A probe at the correctly located chunk agrees with the counts. The scene's address is
`surface address 0 3 1032 4 0 -1.1`, which by the syntax in `docs/debug-dsl.md` and the
`sscanf` in `src/core/debug_control.c` means face 0, u 3, v 1032, altitude 4, yaw 0,
pitch -1.1 — the first field is the face, there is no body id, and the fifth is blocks
above the sampled terrain rather than an absolute radial. That address resolves to
chunk face 0, u 0, v 64, and regenerating the 25×25 neighbourhood around that chunk
gives 6.72 sections per column against the counted 6.81.

Two earlier probes disagreed because they sampled two other places, not because
generation differs from the live world: one read the address as (body, face, u, v,
radial) and sampled chunk face 3, u 64, v 0, giving 4.21, and the first one divided
map coordinates by 16 and sampled face +X, chunk (127, 55), giving 3.52. Reading a
six-field statement whose fields are face/u/v/altitude/yaw/pitch as a different shape
is how a probe reports a confident number about a place nobody asked about; it is also
how the probe driver added in `tools/probe/` got the same field order wrong on its
first pass, which a review caught.

The third correction is the one above: the "0.76 ms should have been visible" argument
was asserted from a single group of runs. Three baseline processes span 0.150 ms on
draw p95 and the two runs with the change span 0.141, so that claim was never testable
at that resolution, and the stage means are the better signal.

## First settled frame

`first_settled_frame=-1` in all three runs, unchanged from the baseline. At capture
the coverage counters read `pending=0` and `submitted=0` but
`target_lod_missing_sections=1425` with `saturated=true`: the 625-slot pool is full,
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
