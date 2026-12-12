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
| U3 | Record baseline visibility and residency costs | Reports distinguish requested, admitted, terrain-ready, visible, shadow-visible and uploaded work, plus queue pressure, settle time, frame p95 and draw p95 for the review scenes | Planned |
| U4 | Build and evaluate a frame-level visible surface result shared by main and shadow rendering | Candidate implementation has deterministic unit coverage; screenshots show no missing or newly visible sections at seam, corner and pole; three-run measurements are compared with the frozen baseline | Planned |
| U5 | Design and implement bounded surface residency tiers | Near collision/edit data, mid-distance mesh data and far-distance simplified data have explicit ownership and limits; no capacity increase is accepted without three-run evidence and memory measurements | Planned |
| U6 | Make runtime lifecycle ownership more explicit | World and surface create/reset/load/unload ownership is documented and covered; `GameStart` delegates by lifecycle boundary; worker shutdown and save/load ordering remain verified | Planned |
| U7 | Unify visual atmosphere and material response | Shared sky, exposure, cloud, water and fog parameters produce consistent lighting across weather and surface scenes; visual comparisons include cost and fallback paths | Planned |
| U8 | Close migration and refresh project documentation | M5.4 and M6 gates are run and recorded; stale claims are corrected; remaining failures and deferred planet work are explicit | Planned |

## Execution order

Complete U0 before implementation. U1 is a small test-and-documentation repair
that makes the existing regression route useful again. U2 and U3 establish
visual and performance evidence before U4 or U5 changes rendering or residency.
U6 can proceed independently after the current migration ownership paths are
mapped. U7 depends on the visual scene set. U8 closes the cube migration only
after its required gates have current evidence.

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

Use the [performance comparison protocol](../docs/performance-comparison.md) for U3 and U4. Preserve the renderer, device, quality, resolution, seed, camera path, timing window and raw captures. Run each side three times, report median and spread, and classify changes with `scripts/perf-compare.sh`. The [migration plan](../docs/cube-migration-execution-plan.md) sets the budgets. Keep saturation visible and assess repeated-route memory growth independently of frame time.

For U4, share section transforms, bounds, mesh revisions and material references for one frame after uploads. Keep camera and light culling independent so off-screen shadow casters survive. Compare both submission lists across camera turns, edits, slot reuse, surface switches and LOD changes. For U5, separate render residency from collision readiness and persistent edits. Test eviction, re-entry and reload before using distant proxies for trees, structures and terrain.

For U6, trace new world, dimension change, load rollback and shutdown before moving state into session-owned contexts. Use the existing surface descriptors for creation, load and debug paths. Keep V30 transactional while assessing per-section codecs and corruption tests. Reuse DSL variables, condition waits and traces for replay. Add versioned fields or structured diagnostics only where a scene needs them.

For U7, compare biome palettes, HUD legibility and shadow contrast across daylight, caves and storms. Check horizon fog, water reflection, wet shores and partial immersion against a shared light and exposure sample. Review both stills and moving transitions at face edges and poles, including shader fallback. Retain the main and shadow pass budgets when selecting detail levels.

## Deferred scope

- Planet cube-grid migration.
- Raising the fixed cube column capacity without measured evidence.
- A general ECS conversion.
- New weather or material features before the shared visual baseline exists.
- Replacing the renderer or adding external rendering dependencies.
