# Runtime, architecture, and visual quality upgrade

This plan turns the review of the current project into bounded implementation
stages. Current project state remains owned by [STATUS.md](../STATUS.md). The
Homeworld cube migration acceptance gates remain owned by the [migration
execution plan](../docs/cube-migration-execution-plan.md).

## Goals

- Keep the normal Homeworld route reliable while closing the existing cube
  migration and E2E fixture gaps.
- Reduce repeated per-frame surface visibility work and make streaming pressure
  measurable before changing residency policy or capacity.
- Keep rendering, simulation and application lifecycle ownership explicit as
  new visual systems are added.
- Define repeatable visual scenes and acceptance checks for the Homeworld,
  planets, weather, water and space.
- Improve visual hierarchy, atmospheric depth and transitions across cube
  edges without hiding coverage or frame-time regressions.

## Constraints

- Preserve the seven-component dependency direction and the SurfaceContract
  boundary.
- Keep worker jobs based on immutable snapshots and keep GPU work on the main
  thread.
- Use the project's DSL and `scripts/run-scene.sh` for visual reproduction.
- Treat measured runtime counters as the source of truth for capacity and
  performance decisions. Retain raw reports and screenshots for each accepted
  comparison.
- Keep Homeworld cube-grid migration separate from the deferred planet
  migration.

## Stages

| Stage | Scope | Acceptance | State |
|---|---|---|---|
| U0 | Establish this plan and link it from the roadmap | `make check-docs` passes; plan is registered and indexed | Complete |
| U1 | Align the game regression route and README with cube-grid, fix water presentation and count canonical chunks by backend | The game script passes through the catalog, boundary movement, underwater scene, marker reload and polar checks. Unit tests distinguish cube faces and bodies. | Complete |
| U2 | Freeze a compact set of deterministic visual review scenes | Scenes cover clear Homeworld, forest, wet weather, snow/night, volcano-water contact, cube seam/corner/pole and planet/space transition. Each has a reproducible DSL route and retained artifact | Complete |
| U3 | Record baseline visibility and residency costs | Reports distinguish requested, admitted, terrain-ready, visible, shadow-visible and uploaded work, plus queue pressure, settle time, frame p95 and draw p95 for the review scenes | Complete |
| U4 | Build and evaluate a frame-level visible surface result shared by main and shadow rendering | Candidate implementation has deterministic unit coverage. Screenshots show no missing or newly visible sections at seam, corner and pole. Three-run measurements are compared with the frozen baseline | Complete |
| U5 | Design and implement bounded surface residency tiers | Near collision/edit data, mid-distance mesh data and far-distance simplified data have explicit ownership and limits; no capacity increase is accepted without three-run evidence and memory measurements | Complete |
| U6 | Make runtime lifecycle ownership more explicit | World and surface create/reset/load/unload ownership is documented and covered; `GameStart` delegates by lifecycle boundary; worker shutdown and save/load ordering remain verified | Complete |
| U7 | Unify visual atmosphere and material response | Shared sky, exposure, cloud, water and fog parameters produce consistent lighting across weather and surface scenes; visual comparisons include cost and fallback paths | Complete |
| U8 | Close migration and refresh project documentation | M5.4 and M6 gates are run and recorded; stale claims are corrected; remaining failures and deferred planet work are explicit | Complete with G4 failure recorded |

## Execution order

Complete U0 before implementation. U1 is a small test-and-documentation repair
that makes the existing regression route useful again. U2 and U3 establish
visual and performance evidence before U4 or U5 changes rendering or residency.
U6 can proceed independently after the current migration ownership paths are
mapped. U7 depends on the visual scene set. U8 records the migration decision. Sign-off requires all five gates to pass.

Every stage is committed separately after its acceptance checks pass. A stage
that fails a required gate records the raw artifacts and the failure before
further tuning.

## Implementation notes

Run `python3 scripts/review-surfaces.py .review/visual` with a fresh output
directory. Each of the ten routes uses a new process at 1280x720 Medium.
`--only forest` selects one route. The space route records both sides of a
ship launch. The contact route verifies heat transfer from a desert vent
into a finite water parcel before capturing the unpaused view. Evaporation
and reload remain separate simulation checks. The two pairs of weather
views share their respective camera positions. Retain the generated DSL,
manifest, trace, log, PNG and matching text report together for each run.
The initial planet and space reports in `.review/u2-first` and
`.review/u2-space3` exposed stale Homeworld coverage after unload. The
runner now checks this boundary on every capture.

U2 retained eleven reviewed captures on Hyprland. The seven Homeworld views
and the contact view are in `.review/u2-freeze`. The planet and launch views
are in `.review/u2-launch`, with all visible sections ready before ascent.
The combined sheet is `.review/u2-launch/final.jpg`. `make test` was
interrupted twice (exit 143). The second run passed the first 141 registered
tests. The remaining `test_volcano_history_cache` and `make test-architecture`
passed separately. A single uninterrupted full run remains part of U8.

### U3 baseline

The [individual captures](../docs/performance/surfaces-2026-12-13/samples.tsv)
and [three-process medians and ranges](../docs/performance/surfaces-2026-12-13/medians.tsv)
cover ten routes. Each site directory also contains the exact DSL and three
raw collector reports. Reproduce with `python3 scripts/review-surfaces.py
.review/profiles --profile` and `python3 scripts/summarize-surfaces.py
.review/summary .review/profiles`. These runs used Hyprland, Ryzen 9 7845HX,
1280x720 Medium and a Wayland NVIDIA GeForce RTX 5060 Laptop GPU. Both render
nodes were visible. The running game opened renderD129 and nvidia0. One
device sample during the suite showed P5 at 180 MHz and 8.26 W. The GPU
timings differ substantially from the earlier record, so do not infer a GPU
improvement across dates. Raw captures live in `.review/u3-edges` and
`.review/u3-views`, except for space in `.review/u3-flight`. The first space
runs hit the surface-only profile gate. Only the replacement runs include
the gate fix. The camera faces open space with zero space chunk submissions.

The timing window is 600 frames after 120 warmup frames. The screenshot
reports the last view, which may follow a readiness wait. The contact image
precedes sampling to preserve the transient. Medium skips alternating shadow
updates. A zero shadow candidate count can indicate a skipped pass. Upload
counts and peaks are lifetime values. Space has no applicable surface settle
time. A missing settling median on a surface means at least one run did not
settle. These baselines do not close G4.

| Camera | Frame p95 ms (range width) | Draw p95 ms (range width) | First settled frame |
|---|---:|---:|---:|
| Seam | 17.360 (0.007) | 9.994 (0.031) | None in three runs |
| Corner | 20.675 (0.251) | 11.628 (0.138) | None in three runs |
| Pole | 9.755 (0.042) | 4.748 (0.034) | 522 (0) |

Forest and snow update p95 reached 16.372 (0.173) and 16.485 (0.181) ms
respectively. Investigate simulation costs separately from section rendering.

### U4 frame reuse

The main and shadow passes share each section's projected geometry and
selected model references, with independent camera and light culling.
Each column has sixteen cache entries. Additional sections use local scratch
and remain drawable. A new frame reselects models after uploads. Stationary
cube geometry is reusable only for the same anchor, slot generation, camera
XZ and map origin. `test_cube_generation` compares the results against the
uncached path across height, position, face, storage, edit and LOD changes.

The [three-process medians](../docs/performance/frame-items-2026-12-13/medians.tsv)
and [captures](../docs/performance/frame-items-2026-12-13/samples.tsv)
use the U3 host, settings and DSL. Compare each site separately with
`scripts/perf-compare.sh .review/u3-edges/seam .review/u4-edges/seam`,
substituting `corner` or `pole` on both sides. All three frame and draw
improvements exceeded their own baseline ranges. The pole update regressed
from 5.115 (0.020) to 5.149 (0.042) ms. The corner still exceeds the
frame, update and draw budgets. Settling did not improve.

| Camera | Frame p95 ms (range width) | Draw p95 ms (range width) | Main visible/drawn | Shadow visible/drawn on update frames |
|---|---:|---:|---:|---:|
| Seam | 14.183 (0.104) | 6.798 (0.106) | 525/308 | 1228/573 |
| Corner | 17.651 (0.143) | 8.517 (0.105) | 1722/1105 | 1422/680 |
| Pole | 8.369 (0.049) | 3.355 (0.021) | 304/219 | 371/289 |

Main counts and shadow counts on update frames matched the baseline. No
visible section lacked its target LOD in any of the nine captures. See the
paired screenshots in `.review/u4-edges/comparison.jpg`.
`make test-cube-surface-matrix-e2e` passed all 31 cases plus `cube_cga_seam`
on Hyprland. The reports and images are in `/tmp/voxelcraft-cube-matrix.O7pgvt`.
`make -j6 test` completed with 142 passes, zero failures and a clean architecture check.

### U5 residency

The [residency decision](../docs/decisions/ADR-006-chunk-streaming-and-mesh-pipeline.md)
keeps collision and edits independent of mesh lifetime. A bounded index now
serves both admission and draw membership. See the [medians and ranges](../docs/performance/residency-2026-12-13/medians.tsv)
and [captures](../docs/performance/residency-2026-12-13/samples.tsv).
The U4 host and settings were unchanged. The NVIDIA device was visible at
P8, 270 MHz and 6.08 W before the experiment. GPU clocks are variable.

| Site | CPU frame p95 ms (range width) | Upload p95 ms (range width) | First settled frame |
|---|---:|---:|---:|
| Seam | 10.012 (0.034) | 0.322 (0.069) | None in three runs |
| Corner | 13.720 (0.152) | 0.448 (0.012) | None in three runs |
| Pole | 7.496 (0.043) | 0.095 (0.001) | 522 (0) |

Run `scripts/perf-compare.sh .review/u4-edges/seam .review/u5-final/seam`
for each site. CPU frame, update and draw improved at all three. Corner
upload increased by 0.008 ms, beyond the baseline range but within 5%.
Seam GPU timing increased by 0.025 ms. The pole GPU baseline had no spread.
The main-pass visible and drawn counts matched U4. No final visible section
was missing its target. V30 and cross-face fluid replays passed.

A separate trial in `.review/u5-edges` filled a ten-job upload batch. The
seam settled at frame 459 (1), but upload reached 0.482 (0.047) ms against
0.317 (0.030) ms in U4. This exceeded the regression limit. The trial patch
is retained with its captures. The shipped limit remains four submissions.

### U6 session boundaries

[ADR-003](../docs/decisions/ADR-003-save-format-and-transactions.md) records
startup failure handling, reset, surface handoff, transaction and shutdown
order. The V30 topology replay caught inverse-projection drift from x=4 to
4.000011. A matching forward projection now preserves the original local
coordinate. The replay passed including the late trailer failure and
byte-identical rollback. Both fresh-process V30 replays and the graphics
startup failure cases passed on Hyprland. The first full run passed 142
binaries but exceeded the game.c architecture limit during this refactor.
Moving window and input lifetime to game_session.c restored the check.

### U7 atmosphere and materials

Surface sky, horizon fog, cloud tint and fallback tint share display-space
exposure. The horizon follows the smoothed immersion amount. Reflections
use that horizon once and fade below the surface. Rain darkens upward-facing
surfaces more than walls and leaves emissive light alone. This film models
rain exposure, without a persistent shoreline moisture simulation.

The [five-site medians and ranges](../docs/performance/atmosphere-2026-12-13/medians.tsv)
and [15 runs](../docs/performance/atmosphere-2026-12-13/samples.tsv) use the U3
host and settings. Each site in `.review/u7-cost` contains the output from
`scripts/perf-compare.sh`. Clear and rain compare against U3, including the
intervening rendering and streaming changes. Edge sites compare against U5.

| Site | CPU frame p95 ms (range width) | GPU p95 ms (range width) |
|---|---:|---:|
| Clear | 6.760 (0.044) | 1.029 (0.005) |
| Rain | 6.906 (0.030) | 1.755 (0.029) |
| Seam | 9.951 (0.075) | 0.447 (0.001) |
| Corner | 13.675 (0.044) | 2.024 (0.079) |
| Pole | 7.436 (0.058) | 0.529 (0.000) |

The comparison flags GPU increases for clear, rain and pole. Corner changes
in frame, draw and GPU times were within baseline variation. All five draw
medians remained below 8 ms. The eleven stills under `.review/u7-visual`
include wet and clear shores, forest and snow-night HUDs, submerged rock,
planet and launch. See `compare.jpg` there. Atmosphere and 600-frame polar
replays passed. `test_world_lighting` checks partial immersion and exposure,
`test_world_renderer` checks no-context fallback, and `test_environment_presentation`
checks weather transitions. Shader failure was not forced on the desktop.

Use the [performance comparison protocol](../docs/performance-comparison.md) for U3 and U4. Preserve the renderer, device, quality, resolution, seed, camera path, timing window and raw captures. Run each side three times, report median and spread, and classify changes with `scripts/perf-compare.sh`. The [migration plan](../docs/cube-migration-execution-plan.md) sets the budgets. Keep saturation visible and assess repeated-route memory growth independently of frame time.

For U4, share section transforms, bounds, mesh revisions and material references for one frame after uploads. Keep camera and light culling independent so off-screen shadow casters survive. Compare both submission lists across camera turns, edits, slot reuse, surface switches and LOD changes. For U5, separate render residency from collision readiness and persistent edits. Test eviction, re-entry and reload before using distant proxies for trees, structures and terrain.

For U6, trace new world, dimension change, load rollback and shutdown before moving state into session-owned contexts. Use the existing surface descriptors for creation, load and debug paths. Keep V30 transactional while assessing per-section codecs and corruption tests. Reuse DSL variables, condition waits and traces for replay. Add versioned fields or structured diagnostics only where a scene needs them.

For U7, compare biome palettes, HUD legibility and shadow contrast across daylight, caves and storms. Check horizon fog, water reflection, wet shores and partial immersion against a shared light and exposure sample. Review both stills and moving transitions at face edges and poles, including shader fallback. Retain the main and shadow pass budgets when selecting detail levels.

## U8 migration review

The [M5.4 measurements](../docs/cube-migration-execution-plan.md#m54-close-coverage-and-performance-evidence)
cover seven fixed scenes and a separate repeated route, each run three times.
G4 failed. Keep the 625-column limit. Investigate the center update cost,
settling at five sites and mesh growth at distances 4 and 8 before repeating
the same comparisons. The measurements predate the M6 cleanup and fluid fix.

[M6](../docs/cube-migration-execution-plan.md#m6-close-g5) retired the debug
activation gate, restricted the legacy adapter to planets and added consumer
boundary tests. The Homeworld water replay now covers evaporation, unloading,
cooling and V30 restoration independently of the desert planet visual route.

The [final audit](../docs/cube-migration-execution-plan.md#m64-run-the-final-migration-gate)
records the commands, exit codes, failure reproductions and artifact paths.
Normal, clean-root and sanitizer runs each reported 142 passes and zero failures.
All 15 graphics scripts passed after freezing the saved-water check before load.
The serial matrix passed 31 cases plus the CGA seam. All 383 runtime fields
resolved. U0–U8 have been executed. G4 remains the outstanding migration gate.

## Deferred scope

- Planet cube-grid migration.
- Raising the fixed cube column capacity without measured evidence.
- A general ECS conversion.
- Independent shore wetness simulation beyond the U7 rain film.
- Replacing the renderer or adding external rendering dependencies.
