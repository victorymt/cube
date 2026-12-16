# Cube-grid coordinates, persistence and migration history

The [cube contract](cube-contract.md) defines versions, identity, ownership and capacity. See [project status](../STATUS.md) for active work and [migration gates](cube-migration-execution-plan.md#3-acceptance-gates) for acceptance evidence. The [October stage records](#integration-history) below describe the original rollout.

## Root cause and scope

The legacy grid enumerates a square of longitude and latitude chunks. Near either pole, meridians converge. At the sampled latitude of 89.967 degrees, a 16-cell edge spanned less than 0.02 physical blocks. Both dry-planet controls reproduced the problem without a landform atlas.

`ChunkGridDistanceFrom` already used spherical displacement through `SurfaceShortestMapOffset`. Retention, level of detail (LOD) and drawing also need the projected footprint of each candidate. See the [physical coverage policy](cube-migration-execution-plan.md#m51-unify-scheduling-admission-and-eviction).

## Coordinate contract

A V2 face spans 262,144 cells. Radial coordinates are metres above the reference sphere. Use arc distance on that sphere for horizontal motion. Convert positions to floats only after subtracting the local frame origin in double precision.

- `SurfaceCubeChunkKey` identifies a surface column by body, face and integer
  face-chunk U/V. It is a separate type from the legacy map-corner key. The
  stable hash includes a topology-version domain and explicit byte order.
- `SurfaceCubeCellNeighbor` and `SurfaceCubeChunkNeighbor` fold a cardinal
  step with exact integer orientation/reversal. The returned reverse edge is
  in the destination face's coordinates. Floating-point projection followed
  by rounding is unsuitable for block/fluid adjacency because it need not be
  bijective. A diagonal near a cube corner must not assume U/V steps commute.
- `SurfaceCubeVertex` evaluates continuous vertex coordinates, including
  face boundaries. Cell centers remain `(u + .5, v + .5)`. The projection and
  face axes agree with existing `SurfaceAddressDirection`.
- `SurfaceCubeNeighborhood` enumerates a deterministic, unique four-neighbor
  graph ball through edges and corners. Graph distance is not physical block
  distance. At radius 12 the worst case is 313 columns. It rejects inadequate
  capacity rather than returning a misleading partial coverage result.

The neighborhood describes adjacency. Physical coverage uses projected distance and a bounded admission pool. Camera altitude, perspective and terrain height also affect which sections appear on screen.

## Vertical streaming

The cube grid accepts signed heights from −16,384 through 16,383 metres.
Ground generation stops at 10,240 metres. The water column can reach
10,900 metres below sea level. Both drainage and voxel sampling use the
uncompressed bed. The legacy map generation ceiling still applies to the
older planetary profiles.

Column jobs resolve the exposed ground, adjoining cliffs across face folds,
shallow beds, water surface and decorations. Deep dives and high flights
request the current 16-metre section and its two neighbours near the player.
Only the original shell stays resident for the lifetime of the column.
The scheduler cancels queued work outside a four-section radius and removes
temporary solid, water and air results after active workers and fluid hooks
release them. Edits survive in the address store and replay as complete
cells, including water volume, when a section returns.

## Coordinate checks

`make test-surface-cube` measures the collapsed legacy edge and checks the following properties.

- All 6,291,456 directed face-boundary cell transitions, including corner cells:
  exact return identity, body/radial preservation, shared vertex positions,
  and consistency between cell and chunk neighbors.
- Face-grid projected 16-cell edges across all six faces: sampled widths are
  9.600–20.372 blocks, with no polar singularity. This is a bounded-distortion
  cube projection, not an equal-area or exactly one-meter voxel projection.
- Radius-12 neighborhoods at face centers, edges and corners: stable order,
  no duplicates, complete cardinal expansion and bounded count.
- Both pole neighborhoods: 25 columns at radius 3 span about 122.23 blocks in
  each tangent direction, in contrast to the collapsed legacy stencil.
- Invalid coordinates, nonfinite projection inputs, capacity rejection and a
  pinned hash vector.

## Topology and save contract (V32)

`SurfaceTopologyVersion` carries independent `kind` and `version` fields:
NONE=0/version 0, LEGACY_MAP=1/version 1, CUBE_GRID=2/version 2. These are
independent of the terrain generator version (currently 11) and the cube-key
hash domain version. See the [activation contract](cube-contract.md) for the
full version matrix.

[The default policy](../src/world/surface_topology_version.h) selects `cube-grid/2` for Homeworld and `legacy-map/1` for planets. Each `WorldSurfaceContext` carries its topology. The planetary policy applies to all planets. [Policy validation](../src/world/surface_topology_version.c) rejects legacy Homeworld descriptors. Normal play and debug travel use the installed policy. [M6](cube-migration-execution-plan.md#m6-close-g5) removed the activation switch.

Snapshot installation rejects unknown, unsupported or inconsistent descriptors without changing the active state or generation. Valid snapshots remain value copies. Generation checks prevent stale jobs from publishing into a replacement world.

Only V32 world files load. After the 19-byte `VOXELCRAFT_SAVE_V32` magic comes
8-byte `TOPOL002`, followed by four little-endian uint32 values: home kind,
home version, planet kind, planet version. The core then stores canonical
`SurfacePose` and a `CUBADDR2` block of `WorldBlockAddress + WorldCell` records.
The old map-space spherical trailer is no longer the authority for surface
identity.

Immediately after inventory, the ship section stores fuel (binary32),
`FLIGHT01`, one byte of flags, cruise setting (binary32), flight distance
(binary64) and two uint32 counters for contacts and loading stops. The low five
bits represent piloting, assist, cruise, braking and a parked Homeworld ship.
When parked, six binary64 values hold body-centred position and tangent heading,
followed by one binary32 yaw. Navigation targets and queued inputs are transient.

After ash and before inventory fractions, `SUBVOX01` stores a little-endian
uint32 recipe ID. Zero ends the section. Recipe 1 stores the Homeworld map X,
map Z, height and yaw as four little-endian binary32 values, then a uint32 count
and that many unique uint32 removal indices. The index is relative to the
recipe minimum in Y/Z/X order with X fastest. Unknown recipes, out-of-bounds
indices, duplicates and removals from original air fail the load. The loader
rebuilds the volume before publishing it. Undo history and GPU models are transient.

Saves through V31 require a new world. Loading leaves these files untouched. The loader checks the format and topology before changing live state. A later failure restores the full V32 checkpoint, including the policy.

On a fresh launch, loading installs the saved policy. F9 and DSL callers reset clocks and input only after a successful load. See [ADR-003](decisions/ADR-003-save-format-and-transactions.md) for transaction boundaries.

### Validation commands

| Scope | Command |
| --- | --- |
| Coordinates, coverage and geometry | `make test-surface-cube` |
| Header bytes and descriptor validation | `make test-one TEST=test_save_format` |
| Homeworld, planet and space round trips, V18–V31 rejection, unsupported topology and late rollback | `make test-surface-topology-e2e` |
| Fresh-process cube edits and water-bearing plants | `make test-cube-v30-reload-e2e` and `make test-v30-cell-reload-e2e` |

### Verification evidence (2026-10-08)

- Historical record: 108 passing binaries in that session; Homeworld v7/v8
  terrain fingerprints and
  existing cube-grid/hash regressions remain unchanged.
- ASan/UBSan suite: 108 passing binaries, with no sanitizer errors.
- Public headers (175), architecture checks and debug CLI contract checks pass.
- Hyprland replay passed in `/tmp/voxelcraft-topology-v29.pZZKYB`; `replies.log`
  records V30 Homeworld/planet/space round trips, V18–V29 rejection, invalid and
  unsupported topology rejection, and late trailer failure after loading another
  body's state. Whole-save bytes match before and after both rejection and rollback;
  the two bodies' edits are also checked through the DSL. Rejected input files
  remain byte-identical. This replay does not establish polar visual coverage.

## Integration history

These notes describe the October implementation stages. The proposed rollout to both Homeworld and planets was narrowed to Homeworld. Later migration work is recorded in the [execution plan](cube-migration-execution-plan.md).

### Original scope and foundations

The original proposal combined a v9 cube base, `cube-grid/2` on both surfaces and V30 saves without migration. It dropped the requirement to preserve v7/v8 terrain fingerprints. See the [version matrix](cube-contract.md) for the adopted combination.

Implemented coordinate and generation primitives:

- `SurfacePose` stores double-precision body-centered position, velocity and
  tangent heading. Geographic initialization and great-circle displacement
  carry heading and velocity continuously across poles and face edges.
- Continuous cube projection and inverse projection agree on X/Y/Z dominant
  axis tie-breaking; cells use center sampling and explicit radial height.
- `WorldBlockAddress` tags surface addresses separately from Space/Nether
  Cartesian coordinates. Hashing excludes padding and inactive union bytes.
  Six-sided neighbors preserve body identity and reject integer overflow.
- Cardinal orientation transport is invertible across every directed face
  boundary, including corner cells. Multi-step corner paths remain ordered.
- `TerrainCubeContext` owns a copied surface snapshot and an immutable atlas;
  retained worker references keep them alive after the owning world releases
  its reference. Sampling reads explicit direction/seed/profile, including
  caves, and does not use mutable world state. Column samples are tied to
  their context and world generation. New v9 base-material fingerprints are
  pinned for Homeworld and a dry planet; decoration/ecology is still pending.
- The original v9 shell started at radial -2048. The old Homeworld's maximum water depth
  (10,900) exceeds the globe radius (~2,607): depths below the first 200 blocks
  were compressed, keeping the deepest baseline 32 blocks above the shell floor.
  The new [vertical streaming](#vertical-streaming) policy supersedes that limit.
- Cube staging columns use existing sparse `ChunkSection` storage, resolving
  air without allocating it and generating deep sections on demand. The real
  chunk index distinguishes cube keys, legacy map keys and Cartesian keys;
  lookup also checks the current slot occupant after reuse.
- `SurfaceCellTriangles` provides the same outward-facing projected geometry
  to ray and continuous box-sweep queries, including fractional block shapes.
  At a box/triangle edge contact the separating normal determines support;
  the triangle's side ID alone does not.
- `SurfaceCoverageCollect` enumerates a physical spherical cap across faces,
  sorts deterministically and reports requested/admitted counts and saturation.
  At the maximum 208-block request the tested corner cases require up to
  1,560 candidates, exceeding the runtime's 625 slots. Saturation is explicit.
  Conservative curved-patch bounds include the full radial interval. This is
  ground coverage, not a high-altitude camera-frustum coverage certificate.

`make test-surface-cube` exercises these primitives, including 20,000 movement
steps around a full meridian, cross-body chunk index separation, generated
sections, worker input lifetime, ray/sweep geometry and independently sampled
coverage. These tests do not establish runtime activation or visual coverage.

Verification of this foundation (2026-10-08): all 113 normal test binaries and
all 113 ASan/UBSan test binaries passed, along with 180 public headers, complete
module/game builds, debug CLI/protocol contracts and architecture checks.
LeakSanitizer required execution outside the ptrace-based sandbox. No polar
visual acceptance is claimed for these changes.

### Runtime consumer checklist from October

The checklist began on 2026-10-08. Annotations include later work through the [M5.3 visual matrix](performance/cube-surface-matrix-2026-11-10.md).

1. Connect runtime coverage to the cube column/section request API described
   below. Cube edit storage and generation replay are implemented, but
   **partially done**: `ChunksUpdateCubeCoverage` now drives streaming on the
   cube path and player edits write cube storage. Decorations and ecology still
   require conversion; fluid now routes section lookup and cross-face
   neighbours through the surface contract.
2. Move player/collision/raycast/fluid coordinates together. Face transitions
   must transport heading and velocity, not just positions. Round-trip edit
   lookup and save/reload must refer to the same cells at every face edge.
   **Done for landing, walking, collision, raycast, edit storage, fluid and V30
   fresh-process restore.**
3. Use the same neighborhood/coverage policy for scheduling, eviction, LOD
   and drawing. Derive conservative bounds from curved mesh geometry. Keep
   `surface_ready`'s existing local readiness meaning and expose separate
   requested/ready coverage diagnostics instead of claiming visual readiness.
   **M5.1–M5.3 are done**: one physical candidate list now drives retention,
   exact-slot eviction, duplicate absorption, stale replacement and
   nearest-first submission under the fixed 625-slot cap. Invalid input leaves
   the resident pool and last observation untouched. `SurfaceCoverageEvidence`
   and `stream.cube.*` expose the full result, separating terrain readiness from
   conservative local visual readiness. Cube LOD selection now uses the same
   physical patch distance as admission and draw culling; main and shadow passes
   only cull the latest admitted set. `render.coverage.*` distinguishes actual
   visible and submitted sections from admitted or target-LOD-ready columns. The
   parameterized Hyprland matrix covers all six faces, 12 edges, 8 corners, both
   poles, a high camera and render distances 4/8/12 with 31 PNG/report pairs.
   The matrix also identified that map-space CGA must skip structures on cube
   chunks without a single canonical map rectangle; M5.3.1 replaces that
   fallback with topology-native CGA planning before performance is frozen.
   The M2 transform/bounds repair now makes mesh vertices and frustum centers use
   the same section anchor frame, closing the vertical stretch.
4. Replay the existing temperate and dry polar scenes using geographic
   targets, then cross poles/face edges on foot, edit blocks, unload/reload,
   and save/reload. Pin the v9 output and enforce memory budgets. Complete V30
   save/reload coverage and the remaining consumer migration before enabling
   the defaults.
   The [M6.4 record](cube-migration-execution-plan.md#m64-run-the-final-migration-gate) documents later Homeworld checks. Planet migration has separate scope.

No Coriolis terrain bias is enabled by this repair.

### Runtime stage 1: generation queue adapter (2026-10-14)

The production worker queue can now execute v9 cube columns and sections using
`TerrainCubePrepareJob` and `QueueCubeChunkGenJob`. This is an internal adapter;
normal `UpdateChunks` still schedules legacy columns. It does not enable
cube-grid, change save defaults, or close polar visual acceptance.

- A prepared cube job owns one reference to its immutable terrain context.
  Successful submission moves that ownership into the queue; failed submission
  leaves it with the caller. The worker uses the retained input rather than
  reading the live world to generate terrain.
- Completion checks body, face, U/V, chunk incarnation, grid namespace and
  world generation. Columns and sections share this check. Stale results never
  replace a different face, body, or reused slot.
- Completion, rejected results, queued cancellation, shutdown and scheduler
  reset release the input. Failed column generation releases its destination
  reservation. Air-only sections retain a resolved marker without allocating
  block storage.
- Generated cube sections dirty their actual cube neighbors, including face
  boundaries. Cube completion deliberately excludes legacy map-coordinate edit
  application and ecology notifications; those consumers must be converted
  before activation. Legacy scheduling, meshing and coverage remain in use.

`tests/test_cube_generation.c` exercises the real terrain generator, storage,
worker queue and completion path with two pthread workers. It covers all six
faces, deep bedrock, implicit air, owner release before worker completion,
duplicate submission, queue capacity, queued cancellation, missing workers,
allocation failure and stale result rejection. Its game environment is a
neutral fixture; it is not an in-game cube-grid acceptance test.

Validation: `make -j12 test all` passed 120 test binaries, public-header checks, <!-- volatile-counts:allow -->
module/game builds, debug CLI/protocol checks and architecture/clean-build
guards. The final focused rerun passed all eight `make test-surface-cube`
binaries and the legacy chunk-streaming test. The cube generation queue test
also passed ASan/UBSan with leak detection enabled.

Polar baseline: the first `test-polar-e2e` run timed out at 90 seconds while
the full suite was running (`/tmp/voxelcraft-polar-e2e.ocPGrS`). After the suite
finished, the independent rerun completed all 600 input frames in 15 seconds
(180-second budget), with artifacts in `/tmp/voxelcraft-polar-e2e.6NHoI5`.
Visual inspection at the time still showed the narrow vertical terrain strip.
The input protocol passed in that run. The original PNG was discarded during workspace cleanup on 2026-10-23. The [later matrix](performance/cube-surface-matrix-2026-11-10.md) includes both Homeworld poles.

### Runtime stage 2: cube edits and column admission (2026-10-14)

`world_cube.h` now exposes main-thread edits keyed by `WorldBlockAddress`.
Homeworld uses body 0 and planetary surfaces use nonzero body identities.
Space/Nether Cartesian addresses, invalid cells/heights and invalid materials
are rejected. The cell hash index supports replacement without duplicate edits;
a second chunk index limits generation replay to that column's edits. Growth
allocates replacement storage before publishing it, with an explicit limit of
1,048,576 edits. World reset and cleanup clear the store.

`WorldCubeBlockAt` returns false for unknown, unresolved terrain, rather than
assuming air. Explicit edits are readable even when the column is unloaded.
Resident resolved sections update immediately, with cross-face dirty propagation.
Edits to ungenerated deep sections stay in the edit store without materializing
an incomplete terrain section. Column and section completion apply the latest
main-thread edits before publication, including edits made during worker execution.

`chunks_cube.h` provides column requests, section requests and explicit release:

- Requests use the production chunk pool and worker queue, with an equivalent
  synchronous path when workers are unavailable. Results distinguish ready,
  pending and unavailable; duplicate requests do not reserve extra slots.
- Allocation uses only free slots. Saturation does not silently evict existing
  columns; the physical-coverage scheduler owns explicit eviction policy.
- Context generation and body identity are checked before admission. Resident
  cube columns retain their world generation, so old snapshot data cannot be
  mistaken for current terrain. Preload promotion survives worker completion.
- Release invalidates the chunk incarnation and cancels queued tasks. Running
  jobs retain their input until completion and fail the stale-result guard if
  their slot has been reused. Edits survive release and subsequent regeneration.
- `ChunksUpdateCubeCoverage` validates and plans against its admitted physical
  candidates before mutation, then releases unwanted or old-generation slots
  and schedules missing columns nearest-first. A repeat request absorbed by a
  current-generation resident increments `duplicates`; an evicted old-world
  resident increments `stale`; saturation remains visible as requested greater
  than admitted.

The expanded `test_cube_generation` fixture covers hash-index growth/replacement,
invalid-address rejection, reserve failure without changing resident terrain,
cross-face/body isolation, deep edits and air-only sections, unload/regenerate,
edits during real asynchronous work, stale context rejection, slot reuse,
preload promotion, pool saturation without eviction, target-LOD readiness versus
fallback meshes, face/edge/corner physical LOD distance and admission-gated draw
eligibility. `test_chunk_streaming` pins missing-target-section stats and commit
of the main/shadow render coverage snapshot.

Validation: `make -j12 test all` passed all 120 binaries, public-header and
module/game builds, debug CLI/protocol contracts and architecture/clean-build
checks. The final preload-promotion revision passed the focused queue/runtime
test and all eight `make test-surface-cube` binaries. The expanded queue/runtime
test also passed ASan/UBSan with leak detection enabled; the final game rebuild
and architecture check passed without compiler warnings. No graphics replay
was used to claim coverage for these data/queue changes.

At the end of this stage, cube-grid was **not** active in normal gameplay and the
new edit store was in memory only. V30 serialization, undo/redo, player
interaction, fluid/ecology notifications, decorations and mesh/rendering
conversion were still pending. M3 later completed V30 persistence and undo/redo;
the other items remain tracked by the migration execution plan. This stage did
not change or re-certify polar visual coverage.

### Runtime stage 3: physical admission and mesh projection (2026-10-14)

Full normal-game integration was selected as the activation gate: the default
must remain legacy until movement, collision, interactions, simulation and V30
persistence are converted and polar gameplay is accepted. No preview mode or
partial default activation was introduced.

`ChunksUpdateCubeCoverage` now owns nearest-first admission and eviction for an
explicit body-centered focus and physical radius. It shares
`SurfaceCoverageCollect`'s cap and capacity policy, rejects stale/invalid input
before mutation, releases stale or out-of-cap cube residents, and preserves
other grid namespaces. Its per-call submission budget includes local radial
section requests. Diagnostics distinguish requested/admitted/ready/pending/missing
columns, submissions, releases and saturation. Column readiness does not assert
collision-layer or visual readiness. The caller still needs to supply the active
cube terrain context; normal `UpdateChunks` remains on the legacy path.

The production synchronous and worker mesh paths now accept cube chunks:

- Main-thread boundary snapshots sample exact cube neighbors, including axis
  transport at corners. Missing terrain remains unknown. Workers consume copied
  blocks/volumes and never dereference resident neighbor columns.
- Vertices project face U/V plus radial height into body axes relative to a
  double-precision section anchor. Triangle normals are recomputed after
  projection. Exact solid faces use one-cell spans. The shared collision/ray
  geometry now uses the renderer's top-face diagonal, since a projected radial
  quad is not planar.
- Mesh completion validates cube namespace, body/face/U/V, world generation,
  slot incarnation and content stamp. Results for stale or different faces
  cannot overwrite the current section.
- Terrain/water and shadow rendering have a cube section transform and
  conservative curved-patch bounds. Draw-distance checks share admission's
  conservative physical footprint metric. Chunk distance uses physical angular
  separation for cube residents rather than treating face indices as map
  coordinates. General coarse LOD selection remains available, but its visual
  behavior and scheduling policy are not yet accepted in cube gameplay.

The generation fixture now tests budgeted polar coverage, opposite-pole eviction,
capacity saturation, invalid/stale input atomicity, all 24 directed face-edge
halo transitions, six-face mesh projection, renderer/collision top diagonals,
render transforms and conservative bounds, and stale mesh rejection. These are
CPU tests of the production pipeline, not an in-game polar visual acceptance.

M1 now supplies one topology-neutral `SurfaceContract` for legacy and cube,
with opaque chunk/section handles, complete `WorldCell` I/O, semantic
neighbours, samples, regions and physical coverage. The active contract is the
single long-lived `TerrainCubeContext` owner; player collision and main
streaming use contract capabilities instead of topology branches.

M2 closed the remaining vertical stretch by applying one section-anchor tangent
frame consistently to mesh vertices, render transforms and frustum bounds. The
new `cube_vertical_geometry_replay.dsl` scene captures the same flat vertical
wall through legacy and cube under Hyprland. That route isolates vertical
geometry and bounds; live cross-face walking and cube polar visual acceptance
were separate gates. [M4](cube-migration-execution-plan.md#m4-close-g3-consumer-migration) covers ecology, decoration and the Homeworld default switch.

Validation: the full `make -j10 test all` run passed all 120 binaries, 193
public headers, module/game builds, CLI/protocol checks and architecture guards.
Final projection/geometry/distance revisions passed the eight cube-grid suites
and the chunk-streaming regression. The expanded cube pipeline test passed
ASan/UBSan with leak detection. No cube-grid gameplay or polar screenshot
acceptance is claimed by this stage.
