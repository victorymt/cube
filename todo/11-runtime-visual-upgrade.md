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
| U0 | Establish this plan and link it from the roadmap | `make check-docs` passes; plan is registered and indexed | In progress |
| U1 | Repair the stale block catalog E2E expectation and update obsolete README topology claims | Targeted game E2E passes its catalog checks and continues through the route; README agrees with the runtime topology policy | Planned |
| U2 | Freeze a compact set of deterministic visual review scenes | Scenes cover clear Homeworld, forest, wet weather, snow/night, volcano-water contact, cube seam/corner/pole and planet/space transition; each has a reproducible DSL route and retained artifact | Planned |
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

## Deferred scope

- Planet cube-grid migration.
- Raising the fixed cube column capacity without measured evidence.
- A general ECS conversion.
- New weather or material features before the shared visual baseline exists.
- Replacing the renderer or adding external rendering dependencies.
