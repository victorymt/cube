# Homeworld cube-grid migration execution plan

- Status: Homeworld gates G1–G5 passed
- Baseline: `aa67764`
- Scope: Homeworld only. Planets remain on `legacy-map/1` for this plan.
- Current truth: [STATUS.md](../STATUS.md)
- Version, identity and capacity contract: [Cube-grid activation contract](cube-contract.md)
- Historical plan: [Cube-grid activation plan](cube-activation-plan.md)

This document owns execution order and exit criteria. It does not replace the
current-state entries in `STATUS.md` or the frozen tables in
`docs/cube-contract.md`. Every completed stage updates `STATUS.md`, records its
evidence here, and lands as its own commit.

## 1. Starting point

At M0 the repository had two surface representations:

- `legacy-map/1` was the default surface backend. V30 stored topology per surface.
- `cube-grid/1` was reachable through the retired DSL command `surface debug cube`.

The cube runtime path already supports landing, walking, picking, edits,
physical coverage streaming, generation and rendering behind that debug entry.
V30 also restores a saved cube topology in a fresh process without that debug
entry. At the M0 baseline, the migration was not complete:

- fluid refuses to run on cube surfaces because its queue keys do not include
  the face identity;
- most ecology, generation, CGA, hydrology and sampling consumers still consume
  map-shaped coordinates or map chunk identity.

Execution state:

| Stage | State | Result |
| --- | --- | --- |
| M0 | complete | The Homeworld-only execution plan and its links are established. |
| M1 | complete | Legacy and cube share the topology-neutral `SurfaceContract`. |
| M2 | complete | Cube mesh vertices, transforms and bounds share the section anchor frame. |
| M3 | complete | V30 persists topology, canonical pose and complete cell edits. |
| M4 | complete | Homeworld consumers use the surface contract and new Homeworld worlds default to cube-grid. |
| M5 | G4 passed | M5.3.1 restored CGA parity. P4 passed M5.4 at `1952060` on 2026-12-13. |
| M6 | G5 passed | The Homeworld activation gate and legacy adapter path are retired. |

This plan deliberately does not migrate planets. The surface interfaces and
V30 records are body-addressed so a later planet plan can reuse them, but no
planet cube acceptance belongs to G1-G5 here.

## 2. Architectural rule

Consumer unification means more than hiding a backend enum. Consumers must use
semantic surface operations and values that do not expose either topology:

- stable identity is `SurfaceAddress`;
- a cell is `WorldCell`, containing block identity and authoritative water
  volume;
- continuous player state is `SurfacePose`;
- chunk and section access uses an opaque surface chunk handle;
- terrain, waterline, bathymetry and biome sampling use surface cells;
- adjacency, regions, coverage and admission are semantic operations.

The world backend, application composition root, save/load code and explicit
debug diagnostics may know which topology is active. Ecology, gameplay,
presentation and ordinary application logic may not. In particular, these
modules must not include cube chunk keys, call `WorldCube*`, call map chunk
lookup helpers, or branch on `SURFACE_TOPOLOGY_CUBE_GRID` to perform gameplay
work.

The contract is implemented as several focused operation tables rather than one
large `SurfaceWorld` interface. Legacy and cube adapters implement the same
contract. The active backend is selected once when a surface is installed.

## 3. Acceptance gates

### G1: cube core visual loop

- Normal startup reaches a stable Homeworld cube surface on Hyprland.
- The player lands, walks, picks and edits on both sides of a face edge.
- A same-process unload/reload preserves cube edits.
- DSL screenshots show neither the vertical stretch nor the green wall.
- Fluid is not part of G1.

### G2: Homeworld V30

- V30 serializes per-surface topology, player `SurfacePose`, and edits as
  `SurfaceAddress + WorldCell` records.
- Block identity, water volume, undo and redo survive save/load.
- A fresh process restores a V30 Homeworld directly from its topology descriptor.
- V29 and older files are rejected with a specific error and are not deleted or
  modified. Invalid, truncated and solid-water records fail transactionally.

### G3: Homeworld consumer parity

- Fluid, water/plant ecology and deterministic generation, entity/ecology,
  CGA, volcano/lava/ash, hydrology/radiation and terrain sampling consume the
  surface contract on Homeworld.
- No production consumer performs a topology branch for Homeworld behavior.
- A new Homeworld defaults to cube-grid while planets continue to work through
  the legacy adapter.
- Cross-face water, flora and structures pass deterministic tests.

### G4: coverage and performance

- Scheduling, admission, retention, LOD and drawing use one physical coverage
  metric.
- Coverage admission is the only source that may add resident columns; LOD,
  main rendering and shadow rendering may cull admitted residents but may not
  silently expand the admitted set.
- Diagnostics distinguish terrain readiness, target-LOD readiness, visibility
  and actual draw submission. `admitted`, `activeLod` or `visible` must never be
  reported as drawn coverage without a draw/collect observation.
- The fixed 625-slot capacity remains the default. Saturation is explicit and
  uses the current nearest-first policy; this plan does not add unbounded
  capacity or a new layered LOD scheme.
- Six faces, face edges, face corners, poles, high altitude and multiple render
  distances pass the Homeworld graphics and performance gates.
- The final evidence records frame time, memory, requested/admitted/ready and
  saturation data from the same machine and scene.

### G5: Homeworld migration close

- Dead Homeworld-only activation paths and map aliases are removed. The legacy
  backend remains for planets.
- Architecture tests reject topology or legacy chunk identity in consumer
  modules.
- Normal, sanitizer, header, DSL, documentation, cross-process save and
  Hyprland graphics gates pass.

## 4. Stages

### M0: establish the execution baseline

**Status:** complete (2026-11-09)

Work:

- add this execution document;
- link it from the current-state and roadmap documents;
- mark superseded plans as historical;
- record the Homeworld-only scope without changing the long-term contract.

Exit evidence: `make check-docs` passed on 2026-11-09 with 73 documents,
0 errors and 0 warnings. Commit the complete M0 change.

### M1: freeze the topology-neutral surface contract

**Status:** complete (2026-11-09)

Work:

- define cell read/write/known, terrain/water/biome sample, adjacency, opaque
  chunk/section, region and coverage operation tables;
- adapt both legacy-map and cube-grid behind those tables;
- allow an independent topology per surface, with Homeworld cube and planets
  legacy for this migration;
- add contract tests and an architecture allowlist for the few topology-aware
  files.

Public interface changes:

- `SurfaceAddress`, `WorldCell` and `SurfacePose` become the consumer-facing
  surface values;
- opaque chunk handles replace public `SurfaceChunkKey` and
  `SurfaceCubeChunkKey` use by consumers;
- no consumer-facing API accepts map `(x,z)` as a generic surface identity.

Exit evidence: both adapters pass `test_surface_contract`; the legacy and cube
tests cover identity, known/read/write cells, opaque chunk/section handles,
horizontal and cross-face adjacency, sampling, region identity, physical
coverage and transactional installation. `test_world_surface_snapshot`,
`test_save_format`, `test_surface_coverage`, `test_world_environment`,
`test_player_collision`, `test_world_block_box` and `test_world_block_landing`
also pass. `make test-headers` compiled 222 public headers, and
`make test-architecture` rejects any new backend token outside the exact
`tests/surface_contract_boundary_allowlist.txt` debt list. M1 uses the
topology-neutral contract as the sole owner of the active cube context. Commit
M1.

### M2: close G1 core cube loop

**Status:** complete (2026-11-09)

Work:

- reproduce the green wall with a deterministic DSL scene and screenshots;
- trace shared projected geometry, section/chunk transforms and model bounds;
- fix the remaining mesh transform issue without introducing a second vertex
  convention;
- add the regression scene and update `docs/debug-dsl.md` if a diagnostic is
  missing.

Exit evidence: `test_cube_generation` now checks every transformed mesh vertex
against the section anchor frame, verifies section bounds contain those
vertices, checks synthetic and real varied-terrain slab extents, and checks
coverage follows a distant face-edge focus. The Hyprland replay
`make test-cube-vertical-geometry-e2e` captures the same flat 5x5 stone wall
through legacy and cube, with both screenshots at camera
`0.000000,10.550000,0.000000`; the cube capture keeps the wall vertical and
aligned instead of stretching it. Artifacts are retained under
`/tmp/voxelcraft-cube-vertical.*`. The green background columns visible near
the original spawn are shared by legacy and cube and are not evidence for this
cube-only transform bug. The screenshot route claims vertical geometry and
bounds, not a live cross-face walk; adjacency, edits and distant coverage remain
covered by `test_cube_generation`. The historical exclusion trail is retained in
[the 2026-10-22 audit](cube-audit-2026-10-22.md). Commit M2.

### M3: close G2 with V30

**Status:** complete (2026-11-09)

Work:

- bump the world save format and surface save schema to V30;
- serialize topology per surface and store edits as complete `WorldCell`
  records;
- serialize canonical player `SurfacePose` state;
- make undo/redo and fluid displacement restore block and water volume
  atomically;
- make startup install the cube backend from a V30 topology record;
- reject V29 and older files without migration or deletion;
- add DSL fields/commands for block type, water volume, submerged state and
  plant flood tolerance as required by the water/plant Stage 5 specification.

This stage absorbs water/plant Stage 5. The detailed behavior remains backed by
`todo/10-water-plant-cell-followups.md`; its ordering and status are governed by
this document.

Exit evidence: `test_save_format`, `test_cube_address_save`,
`test_game_save_spherical`, `make test-cube-save-reload`,
`make test-cube-v30-reload-e2e`, `make test-v30-cell-reload-e2e` and
`make test-surface-topology-e2e` pass. V30 uses `TOPOL002`, canonical
`SurfacePose`, and a `CUBADDR2` `WorldBlockAddress + WorldCell` edit block.
Fresh processes restore cube topology without the debug gate. V29 and older are
rejected without modification, late corrupt payloads restore the checkpoint,
and volume-aware undo/redo plus plant/air water cells survive a fresh load.
Commit M3.

### M4: close G3 consumer migration

Each substage is independently reviewable, verified and committed. A substage
starts by reproducing its actual failure with the project DSL or `--debug-*`
diagnostics; missing diagnostics are added through the DSL and documented.

#### M4.0: shared consumer fixture

**Status:** complete (2026-11-09)

Build one contract-driven fixture whose assertions run unchanged against both
legacy and cube surfaces. It must cover known/read/write cells, terrain and water
samples, opaque chunk identity, horizontal and cross-face neighbours, and an
unload/reload cycle with two cube faces that share the same U/V. This stage does
not change production behavior.

Exit: both adapters pass the same fixture; cube capability-gated operations are
tested without introducing a topology branch into the fixture. Commit
`test(surface): add shared consumer contract fixture`.

Exit evidence: `tests/surface_contract_fixture.c` now owns the shared
known/read/write, sample, opaque chunk/section, bidirectional neighbour,
cross-face, distinct-chunk and reload assertions. Both adapters pass it through
`./build/normal/tests/test_surface_contract`; the cube case installs two faces
with the same U/V and verifies that their chunk identities remain distinct.
`make test-surface-cube` passes all eight focused binaries. No production code
changed.

#### M4.1: fluid chunk identity

**Status:** complete (2026-11-09)

Replace the fluid queue, edit index, chunk bucket and checkpoint authority with
`SurfaceAddress` for cells and opaque `SurfaceChunkHandle` for chunks. The legacy
`(surfaceId, chunkX, chunkZ)` pair is no longer an identity. Keep lookup and
state mutation in `fluid.c` under `SurfaceContract`; any runtime chunk access is
an internal world contract operation, never a cube-key decode in fluid code.
Cube fluid remains disabled at the end of this stage.

Exit: two cube faces with the same U/V never share a bucket; legacy fluid tests
remain green; fluid checkpoints and section unload/reload preserve face
identity through the codec fixture. Commit
`refactor(fluid): key queues by surface chunk handle`.

Exit evidence: fluid queue cells and edit records carry canonical
`SurfaceAddress` identity, and queue buckets are keyed only by opaque
`SurfaceChunkHandle`. FLD3 persists the address, chunk handle and legacy
coordinate alias, while FLD1/FLD2 remain readable. `test_fluid` proves two cube
faces with equal U/V have different chunk identities, and its FLD3 checkpoint
round trip is byte-identical. `make test-cube-save-reload` and
`make test-v30-cell-reload-e2e` pass, and all legacy fluid cases remain green.
Cube simulation is still disabled pending M4.2. Commit
`refactor(fluid): key queues by surface chunk handle`.

#### M4.2: enable cube fluid

**Status:** complete (2026-11-09)

Remove the cube early return and route cell lookup, vertical and horizontal
neighbours, dirty marking and saved-vs-implicit section handling through the
surface contract. Add deterministic cross-face flow and conservation tests plus
a DSL scene that fills, drains and reloads water across a face edge. Saving,
loading and section unload/reload must not copy water to another face.

Exit evidence: `test_fluid_cube` installs a real cube contract and two loaded
cube chunks across a face edge, carries finite water across the edge and checks
total conservation. The Hyprland replay `make test-cube-fluid-face-edge-e2e`
repeats the scenario through the DSL. `surface pose LONGITUDE LATITUDE RADIAL
YAW PITCH` and the `fluid.inspect_*` fields were added to make geographic edge
placement and targeted fluid inspection deterministic. Cube cell lookup,
neighbour stepping, dirty marking and chunk reload now route through the
surface contract. Commit `feat(fluid): run volume simulation across cube faces`.

Exit: cube and legacy fluid suites pass the same conservation cases; the DSL
scene reproduces the edge flow; `make test-cube-save-reload` passes. Commit
`feat(fluid): run volume simulation across cube faces`.

#### M4.3: water/plant Stage 3

**Status:** complete (2026-11-09)

Implement the Stage 3 specification in
`todo/10-water-plant-cell-followups.md`: deterministic flood tolerance, bounded
exposure and recovery, plant anchoring, and volume-based water queries in
player, fauna, flora and spawn paths. Do not derive occupancy from
`GetBlockAt(...) == BLOCK_WATER`.

Exit: dry, saturated, briefly submerged and chronically submerged fixtures pass
for every tolerance class; drainage and flow do not dislodge anchored plants;
dead plants are removed exactly once without duplicating biomass or structures.
Commit
`feat(ecology): couple plant survival to cell water volume`.

Exit evidence: flora taxa now classify intolerant, tolerant and aquatic plants;
`FloraFloodAdvance` provides bounded deterministic exposure, damage and dry
recovery. `ChunksAdvanceFloraFlood` runs on each simulation step, removes only
the dead structure's owned blocks and preserves the water volume in the shared
cell. `test_flora_taxa` and `test_flora_flood` pass the tolerance, recovery,
removal and water-preservation cases. Water sampling in player, fauna and spawn
paths now uses cell volume rather than block identity. Commit M4.3.

#### M4.4: water/plant Stage 4

**Status:** complete (2026-11-09)

Implement the Stage 4 generation order: substrate and caves, basins/oceans/lakes
with volume, shoreline plants from the established waterline, then rooted plants
and decorations. Writes must preserve the independent block and water fields,
and pass order, hashes and tie-breaking must not depend on worker count or chunk
arrival order.

Exit: fixed seeds produce identical block and water-volume output with one and
multiple workers; generated water is not erased by later passes; shoreline,
wetland and aquatic placement satisfy their traits. Commit
`feat(terrain): order water and flora generation deterministically`.

Exit evidence: planet generation now samples columns first, then runs separate
substrate, liquid, shoreline-cover and ecology-decoration passes; Home
generation places shoreline cover before general ground cover and rooted trees.
`test_terrain_scale` compares repeated full-cell hashes and flora structures,
and checks that generated water cells remain valid when they carry plants. The
intended shoreline output changed the pinned temperate planet baseline; the
other planet baselines and all existing landform checks remain unchanged.
Commit M4.4.

#### M4.5: entities and ecology

**Status:** complete (2026-11-09)

Move entity ground queries, spawn placement, flora updates and regional ecology
inputs from map chunk identity to surface cell/sample/region operations. Keep
off-screen state deterministic and avoid treating an unresolved cell as air.

Exit: shared legacy/cube fixtures cover ground, blocking, spawning and flora at
face centres and edges; no ecology consumer names a backend chunk key or
topology enum. Commit `refactor(ecology): consume surface cells and samples`.

Exit evidence: `WorldSurfaceCellAt`, `WorldSurfaceCellKnownAt` and
`WorldSurfaceBiomeAt` expose contract-backed cell and sample reads to ordinary
consumers. Entity collision, ground support, movement, aquatic spawn search,
wildfire shelter and roof checks use the cell facade; unresolved cells are
conservative and no entity consumer falls back to legacy map blocks. Home and
planet ecology height queries use `WorldSurfaceHeightAt`, with the Home biome
read through the contract. `test_surface_contract`, `test_world_environment`,
`test_entity_replay`, `test_entity_ecology` and `test_ecology_system` pass, and
the complete `make test` run reports 135 passed, 0 failed. Hyprland
`test-cube-fluid-face-edge-e2e` and `test-v30-cell-reload-e2e` also pass. Commit
M4.5.

#### M4.6: CGA

**Status:** complete (2026-11-09)

Plan and clip CGA structures in surface cells, including structures that cross a
face edge. Keep grammar versions unchanged unless grammar semantics actually
change; adapt address transport, occupancy and clipping behind the surface
contract.

Exit: deterministic house, dungeon and classical-complex fixtures produce the
same logical cells on legacy and cube; no block is duplicated or dropped at a
face edge. Commit `refactor(cga): place structures in surface cells`.

Exit evidence: CGA planning now accepts a bounded map-space planning region and
an explicit terrain sampler and world seed. The legacy chunk path supplies the
existing `TerrainHeight`/`BiomeAt` sampler, while cube column and section jobs
sample the immutable cube context at the corresponding `SurfaceAddress`.
Expanded writes are emitted through `CgaVisitSurfaceCells`, which converts each
logical map cell to the topology-neutral surface address before the cube writer
clips it to the staging chunk. `test_cube_generation` expands house, dungeon and
classical-complex fixtures across a real face transition and verifies that both
faces receive cells without duplicate or missing addresses; it also checks
seeded, bounded planning is deterministic and stays within the fixed feature
capacity. `test_cga_voxel`, `test_cube_generation`, `test_terrain_cube` and
`test_terrain_scale` pass, as do `make test-headers`, `make test-werror`,
`make test-architecture`, the Hyprland `test-cube-fluid-face-edge-e2e` and
`test-v30-cell-reload-e2e` runs, and the complete `make test` run (135 passed,
0 failed). Commit M4.6.

#### M4.7: volcano, lava and ash

**Status:** complete (2026-11-09)

Migrate volcano addresses, history search and section effects to surface
identity. Keep finite-volume lava/water displacement and persistence semantics
unchanged while removing map chunk lookup from gameplay behavior.

Exit: volcano history, mountain, overlay and water-contact suites pass on cube
and legacy; cross-face and polar search cases return canonical surface cells.
Commit `refactor(geology): address volcanic systems through surfaces`.

Exit evidence: lava and ash cells now have address-native APIs, identities,
neighbour traversal and persistence; volcano observation and nearest-source
queries accept `SurfaceAddress`; `WorldSurfaceCellRuntimeAt` gives overlays a
contract-backed chunk/local render location. The gameplay boundary read caches
known cell occupancy by edit revision, so live-flow growth no longer issues a
contract/chunk lookup for every repeated neighbour check. Focused `test_volcano`,
`test_volcano_history`, `test_volcano_history_cache`, `test_lava`, `test_ash`,
`test_block_collection`, `test_game_save_spherical` and `test_render_volcano`
pass. `make test-werror` and `make test-architecture` pass. The complete Hyprland
`volcano_live` scene now passes in 41 seconds with 600 supplied lava units,
1,628 records, 1,549 hot cells, zero volume error and the save/load replay.
Commit M4.7.

#### M4.8: hydrology and radiation

**Status:** complete (2026-11-10)

Bind precipitation, groundwater, runoff, radiation regions and activity to
opaque surface region handles. A region transition must use the contract's
semantic region operation rather than comparing backend chunk coordinates.

Exit: hydrology and radiation fixtures run on both adapters with equivalent
region results; cube face-edge regions do not leak across faces; no consumer
branches on topology for Homeworld behavior. Commit
`refactor(hydrology): bind activity to surface regions`.

Exit evidence: hydrology and radiation locations now carry
`SurfaceRegionHandle`, with address-based bind/feedback APIs for the local and
global runtimes. Gameplay composition binds the player surface address instead
of a canonical map cell. `test_surface_contract` installs both adapters, binds
the same hydrology and radiation region through the contract, verifies
address-based feedback, and proves an adjacent face does not satisfy the bound
region. Review follow-up made weather, debug and plugin queries address-native;
hydrology feedback now maps `SurfaceAddress` back to its canonical 128x128
sampling cell, and same-face movement into another sampling region resets the
solver. Radiation state v2 persists the region handle so save/load rebinding
does not discard the column. The fixture also verifies non-zero feedback at one
cell, zero feedback at a neighboring cell in the same semantic region, and
preservation after save/load. `test_hydrology_runtime`,
`test_radiation_runtime`, `test_surface_contract`, `test_interaction_raycast`,
`test_weather_runtime`, `test_game_save_spherical`, `test_save_format`,
`make test-werror`, `make test-architecture`,
`make test-v30-cell-reload-e2e` and the complete `make test` run (135 passed,
0 failed) pass. Commit M4.8.

#### M4.9: terrain sampling cleanup

**Status:** complete (2026-11-10)

Migrate the remaining elevation, waterline, bathymetry and biome callers to one
surface sampling path. Remove obsolete map-only aliases from consumer modules
and shrink `tests/surface_contract_boundary_allowlist.txt` to the exact paths
that still require app composition or explicit diagnostics.

Exit: no gameplay, ecology or presentation consumer calls map chunk lookup or a
cube chunk key; sampling fixtures agree across adapters; architecture tests use
the reduced allowlist. Commit `refactor(world): finish surface sampling migration`.

Exit evidence: `SurfaceContractSample` now carries elevation, sea level, water
surface, slope, seabed, water depth, bathymetry zone/material and optional
planet biome. Both legacy and cube adapters construct it through one shared
conversion routine, including lake and river waterlines. `WorldSurfaceSampleAt`
is the consumer-facing sample; `WorldSurfaceBathymetryAt`,
`WorldSurfacePlanetBiomeAt`, `WorldSurfaceBiomeAt` and `WorldSurfaceHeightAt`
are typed views over it. Home map rendering, image import, HUD altitude, landing
selection, environment feedback, hydrology inputs, geology checks, discovery
and ecology now use that path. `tests/test_surface_contract.c` compares the
world facade with both adapters and rejects planet-biome leakage on Home;
`test_world_environment` pins landform waterline conversion and typed views.
The architecture gate rejects raw terrain, waterline and planet-biome sampling
in gameplay, ecology and presentation. `make test-headers`, `make test-werror`,
`make test-architecture` and the complete `make test` run (135 passed, 0 failed)
pass. Commit M4.9.

#### M4.10: default Homeworld cube switch

**Status:** complete (2026-11-10)

Change only the new-Homeworld default to cube-grid. Planets continue to select
the legacy adapter. Keep the debug activation route temporarily for explicit
cube tests, but normal Homeworld creation, save, load, streaming and gameplay
must no longer require it.

Exit: a fresh normal Homeworld starts as cube-grid; a planet round trip still
uses legacy; every M4 consumer scenario passes; production consumers have no
Homeworld topology branch. Record the final M4 evidence in this section and
`STATUS.md`. Commit `feat(world): default Homeworld to cube-grid`.

Exit evidence: `WORLD_SURFACE_TOPOLOGY_DEFAULT` is now Home cube-grid/1 plus
planets legacy-map/1. Normal new-world creation opens the cube runtime gate,
samples spawn terrain through `WorldSurfaceSampleAt`, and streams through the
contract's physical coverage path without `surface debug cube`. V30 load installs
the saved per-surface policy before creating its contract. `surface debug home`
switches Home back to cube-grid; `surface debug cube` remains the explicit cube
switch. The Hyprland `test-surface-topology-e2e` verifies normal-start cube
topology and coverage, cube edit save/load, legacy planet behavior, rejected
Home legacy topology, retired/unsupported headers, transactional rollback and a
non-surface save. `test-cube-fluid-face-edge-e2e`,
`test-cube-v30-reload-e2e`, `test-chunk-diagnostics-e2e`,
`test-debug-graphics-e2e`, `test-cube-vertical-geometry-e2e`,
`make test-headers`, `make test-werror`, `make test-architecture` and the
complete `make test` run (135 passed, 0 failed) pass. Commit M4.10.

### M5: close G4

#### M5.0: freeze the coverage evidence surface

**Status:** complete (2026-11-10)

Freeze one fixture and diagnostic schema for requested, admitted, ready,
pending, missing, submitted, released and saturated values. Separate local
terrain readiness from visual readiness. Commit
`test(coverage): freeze physical coverage evidence`.

Exit evidence: `SurfaceCoverageEvidence` now owns the stable count schema plus
`mesh_ready`, `local_terrain_ready` and conservative `visual_ready` fields.
`GameCoverageEvidenceCapture` combines the latest cube coverage observation with
local collision/terrain readiness and resident mesh presence; the DSL resolves
all fields under `stream.cube.*`, including `available`, and no longer has a
second partial mapper in the LOD module. `tests/coverage_evidence_fixture.c`
pins every field and the visual-readiness rule, while
`tests/test_coverage_evidence.c` verifies local terrain readiness, mesh presence
and saturation remain distinct. `make test-surface-cube` reports 9 passed,
0 failed; the Hyprland topology E2E confirms the normal-start cube evidence
fields and the complete `make test` run reports 136 passed, 0 failed. Commit
M5.0.

#### M5.1: unify scheduling, admission and eviction

**Status:** complete (2026-11-10)

Make scheduling, admission, retention and eviction consume one physical
coverage result while preserving the 625-slot nearest-first policy. Stale,
duplicate and saturated requests must remain explicit and atomic. Commit
`refactor(streaming): share one physical coverage result`.

Exit evidence: `ChunksUpdateCubeCoverage` now validates the physical candidate
set and builds a complete retention/submission plan before mutating the pool.
The same admitted list chooses survivors, exact-slot evictions and nearest-first
column jobs; invalid or stale coverage input leaves the pool and last diagnostic
observation untouched. A current-generation resident absorbs its request as
`duplicates`; an old-generation resident increments `stale`, is released and is
replaced without exceeding the fixed 625-slot capacity. `duplicates` and `stale`
flow through `CubeCoverageStatus`, `SurfaceCoverageStatus`,
`SurfaceCoverageEvidence`, `stream.cube.duplicates` and `stream.cube.stale`.
`test_cube_generation` covers stale replacement, repeat-request absorption,
saturation and invalid-input atomicity; `test_coverage_evidence` and the shared
fixture pin the expanded evidence schema. `make test-surface-cube` reports 9
passed, 0 failed, the Hyprland `test-surface-topology-e2e` passes,
`make docs-probe` resolves 306 of 306 fields, `make test-headers`,
`make test-werror`, `make test-architecture` pass, and the complete `make test`
run reports 136 passed, 0 failed. Code commit `6fdaa34`.

#### M5.2: align LOD and drawing readiness

**Status:** complete (2026-11-10)

Make LOD selection and drawing consume the same coverage and readiness model.
Do not report requested or admitted slots as drawn coverage, and do not hide
saturation behind a larger distance or silent eviction. Commit
`refactor(render): consume physical coverage readiness`.

Work:

- Replace the cube LOD selector's graph-coordinate distance with the same
  physical metric used by coverage admission and `ChunkWithinDrawDistance`.
- Make main rendering and shadow rendering consume the last coverage admission
  set and the same physical radius. They may cull residents, but must not draw a
  cube column that the current observation refused to admit.
- Expose that admission membership as a bounded, read-only snapshot with an
  observation sequence and opaque chunk handles. Presentation must not receive
  raw cube keys or introduce a second ownership/admission list.
- Replace "any resident mesh exists" evidence with explicit readiness for the
  target LOD. Keep fallback meshes drawable, but never count a fallback as
  target-LOD readiness.
- Add a read-only render snapshot that reports target/active LOD histograms,
  target-LOD-missing sections, physically visible sections, and solid/water/
  flora draw submissions for the main and shadow passes separately. `drawn`
  must come from the collect/draw path, not from the admission counters.
- Extend tests across a face center, face edge and face corner: LOD distance,
  draw-distance culling and shadow eligibility must agree, and saturation must
  not enlarge the radius or bypass the 625-slot cap.

Exit evidence: cube LOD selection now uses the same minimum physical patch
distance as coverage admission and draw culling. Main and shadow rendering
consume the latest opaque-handle admission snapshot; they can cull admitted
columns but cannot draw a column outside that observation. `ChunkTargetLodReady`
and `ChunkTargetLodMissingSections` replace the old any-mesh readiness shortcut,
while `render.coverage.*` records target/active LOD histograms, missing sections,
admission/distance/frustum culling and actual solid/water/flora submissions for
main and shadow passes separately. The E2E probe first aims the camera at the
surface, then verifies that stream and render observation sequences match and
that admitted, visible and drawn counters remain distinct. `test_cube_generation`,
`test_chunk_streaming`, `test_coverage_evidence`, `test_surface_contract`,
`make test-surface-cube` (9 passed, 0 failed), the Hyprland
`test-surface-topology-e2e`, `make docs-probe` (341/341 fields),
`make test-headers`, `make test-werror`, `make test-architecture` and the
complete `make test` run (136 passed, 0 failed) pass. Code commit `5e4fdc3`.

#### M5.3: run the six-face visual matrix

**Status:** complete (2026-11-10)

Add deterministic Hyprland scenes for all six faces, face edges, corners, both
poles, high altitude and multiple render distances. Each scene records camera,
focus, requested/admitted/ready counts, saturation and screenshot artifacts.
Commit `test(cube): cover the Homeworld visual matrix`.

Implementation and evidence:

- Drive the matrix from one parameterized DSL route and a data table, not
  copy-pasted scene files.
- Cover all six face centers, all 12 unique cube edges, all eight corners, both
  geographic poles, a high-altitude camera and render distances 4, 8 and 12.
- For every case record the active face/camera/focus, requested/admitted/ready/
  saturated values, target/active LOD histograms, missing target-LOD sections,
  visible/drawn sections, draw calls, triangles, queue peaks and screenshot path.
- Pass only when a non-saturated case has no central terrain gaps, edge and
  corner routes show no seam gap/overlap, pole views no longer show the legacy
  narrow strip, and LOD evidence agrees with the drawn sections. Saturated cases
  remain explicit and may not be asserted as complete visual coverage.

Exit evidence: `tests/test_cube_surface_matrix_e2e.sh` generates one DSL route
from `tests/cube_surface_matrix.cases` and runs 31 Hyprland scenes at 1280x720:
6 face centers, 12 edges, 8 corners, both poles, one 128-block-high camera and
render distances 4/8/12. `surface address` supplies integer cube identity;
`fly on` holds altitude without a pause menu. Each scene waits for local terrain,
visible/drawn terrain and target-LOD stability, then captures a PNG plus a
format-v13 report containing coverage and render evidence. The final run passed
31/31 with no missing draw, no visible target-LOD miss, no invalid saturation
pair and no local-terrain failure. Eleven cases were unsaturated; twenty
edge/corner cases were explicitly saturated at 625 admitted columns with
`requested > admitted`. Generation/mesh queue peaks were 62/8. The visual
contact sheet showed terrain and water across all six faces, seams, corners,
poles and distances without the legacy polar narrow strip. The durable metric
table and run recipe are in
[`docs/performance/cube-surface-matrix-2026-11-10.md`](performance/cube-surface-matrix-2026-11-10.md).

M5.3 also corrected three latent boundaries exposed by the matrix: cube
`SurfaceBlockReadyAt` now applies the current map origin; `SurfacePoseFromAddress`
uses a double-precision position-derived tangent frame; and map-space CGA
chunks that cannot form one canonical rectangle (polar or seam-global-wrap) now
retain cube base terrain while omitting CGA structures. Representable chunks
still plan structures normally. This limitation must remain explicit until CGA
planning is topology-native.

Code commit target: `test(cube): cover the Homeworld visual matrix`.

#### M5.3.1: restore CGA structure parity at cube seams and poles

**Status:** complete (2026-11-30)

Production column and slab fixtures verify complete dungeon walls at twelve edges, eight vertices, both poles and an interior control. Seed 1234 reproduces both seam walls through the Hyprland DSL in `cube_cga_seam`. Site ownership and the corner footprint restriction are recorded in the [cube contract](cube-contract.md).

Design and proposed production-entry tests are in the [Homeworld landscape review](architecture/43-homeworld-landscape-2026-11-30.md).

M5.3 proved terrain, coverage, LOD and drawing across the full cube topology,
but exposed a consumer-parity gap: map-space CGA planning cannot represent every
face-edge, corner or polar cube chunk as one canonical map rectangle. Those
chunks currently keep base terrain and omit CGA structures. Complete the CGA
consumer migration before freezing performance on the final workload.

Work:

- Replace the single map-rectangle planning assumption with topology-native
  bounds expressed through `SurfaceAddress`, cube chunk identity and semantic
  neighbors.
- Plan structures for a cube chunk plus the required conservative halo without
  scanning an unrelated global longitude range at poles or seams.
- Deduplicate cross-face and cross-chunk features before writes; a structure
  spanning an edge must write each cell once through its canonical surface
  address.
- Remove the M5.3 polar/global-wrap and unrepresentable-bounds fallbacks once all
  cube chunks have a valid planning path.
- Add deterministic fixtures for both sides of all face-edge classes, corners
  and both poles. Verify repeated generation is byte-stable, structures crossing
  seams are complete, and no feature is duplicated or dropped.

Exit: no cube chunk silently skips CGA because of map-space bounds; seam/polar
fixtures contain the expected structures; CGA writes use `SurfaceAddress` only;
the final workload is stable enough to freeze for M5.4. Commit
`refactor(cube): make CGA planning topology-native`.

#### M5.4: close coverage and performance evidence

**G4 passed in P4 on 2026-12-13.**

The [P4 report](performance/p4-2026-12-13/README.md) records 30 processes
at `1952060`. All seven stationary sites passed the absolute and frozen
same-host budgets on three-run medians. The slowest median CPU frame p95 was
13.235 ms at the corner (range width 0.359 ms). The seam settled in 275
frames (range width 2). Both sites saturated the 625-column pool. All
admitted columns reached target detail. The empty control took 338 frames
once and the seam exceeded the draw budget once. The short route ended at
its checkpoint size, with higher CPU and upload times than V6. The report
also records the clear and rainy Pine Bay controls and the graphics matrix.

**Earlier V6 retest on 2026-12-13**

The [V6 measurements](performance/v6-2026-12-13/README.md) cover seven
stationary sites, the repeated route and a separate V5/V6 comparison at Pine
Bay. CPU update alone exceeded the frame budget at all three center distances.
Five sites missed the settling target. The [relative budgets](performance/v6-2026-12-13/g4/relative.tsv)
also show peak mesh growth above 10% at all three center distances and peak
RSS growth above 10% at distance 4 against the November baseline.

**Earlier U7 measurements on 2026-12-13**

The [21 samples](performance/g4-2026-12-13/samples.tsv),
[medians and range widths](performance/g4-2026-12-13/medians.tsv) and adjacent
raw reports cover three fresh processes per site. The U7 working tree was
measured before removing the activation gate. Use `scripts/profile-cube-landscape.sh`
with an empty directory. The host was a Ryzen 9 7845HX under Hyprland at
1280×720 Medium with the NVIDIA GeForce RTX 5060 Laptop GPU. The device was
visible at P4, 487 MHz and 11.32 W before the suite. Frequency varied. The
November record predates ground cover. Some GPU and update measurements
differ by more than a factor of two. These are budget failures or observations
for this build, with no attribution to a specific change. The per-site
`comparison.txt` files use `scripts/perf-compare.sh` against each site's three
November reports. The raw screenshots and logs remain in `.review/u8-matrix`.
The first summary mislabeled effective distance as requested columns and used
run 1 for settling. Keep the original file there. The corrected reducer reads
all three capture reports and matches `.review/u8-matrix/corrected.tsv`.

| Site | Requested / admitted / ready | Frame p95 ms (range width) | Update p95 ms (range width) | First settled frame (range width) |
|---|---|---:|---:|---:|
| Seam | 942 / 625 / 625 | 9.910 (0.221) | 5.604 (0.071) | None in three runs |
| Corner | 1342 / 625 / 625 | 13.657 (0.060) | 7.442 (0.059) | None in three runs |
| Pole | 328 / 328 / 328 | 7.406 (0.010) | 4.649 (0.023) | 522 (0) |
| Center | 328 / 328 / 328 | 27.360 (0.097) | 24.714 (0.077) | 387 (1) |
| Distance 4 | 52 / 52 / 52 | 19.511 (0.085) | 18.341 (0.093) | 45 (1) |
| Distance 8 | 154 / 154 / 154 | 25.377 (0.213) | 23.517 (0.191) | 154 (0) |
| Empty | 328 / 328 / 328 | 7.701 (0.036) | 4.452 (0.041) | 506 (1) |

All six occupied cameras saw the asserted stone-brick wall, including both
sides at the seam. Local terrain was ready and models were submitted. The
seam and corner saturated. Draw, upload, GPU, queue and synchronous rebuild
limits held. Center and both lower distances failed update, frame and frame
regression limits. Distance 4 and 8 exceeded the 10% mesh growth allowance.
RSS stayed inside 10%. Only the two lower distances settled within 300 frames.
No capacity changes were made. Investigate center simulation work separately
from mesh scheduling. Do not sign off G4 based on `report_status`.

The [three built-in route reports](performance/g4-2026-12-13/repeat) were
collected with `--perf --debug-resolution=1280x720 --perf-report repeat.keyvalue`
in `.review/u8-repeat`. At effective distance 3, checkpoint and final estimated
mesh buffers both measured 19,093,272 bytes in all three runs (range width 0).
This checks the collector's settled checkpoint after repeated motion. It does
not establish long-run stability at distance 12.

**Historical baseline from 2026-11-30**

The [scene medians](performance/homeworld-cga-2026-11-30/medians.tsv) and adjacent per-run key/value files record three fresh processes per scene at 1280×720 on an AMD Ryzen 9 7845HX under Hyprland. Run `scripts/profile-cube-landscape.sh` to reproduce the stationary workload before the separate ground-cover change. The six occupied scenes validate a dungeon wall. The empty control uses the seed and anchor verified in the column tests. Base distances 2 and 6 at the center camera yield measured distances 4 and 8.

The CPU frame p95 medians were 23.908 ms at the seam and 25.218 ms at the corner, against 16.7 ms. Draw p95 was 16.821 and 17.654 ms there, against 8 ms. The generation/mesh pipelines never stayed idle for 30 consecutive frames in either 720-frame observation. The pole and center first settled at frames 523 and 410, against 300. Both edge and corner views reached the 625-column cap. Every final capture had local terrain ready and positive draw submissions. GPU and upload medians stayed within their budgets, with zero synchronous rebuilds. `report_status` in the raw collector output covers its own checks. G4 uses the budgets below. The stationary runs establish the first baseline; same-scene regressions and repeated-route resource growth remain unverified.

The [post-ground-cover draw breakdown](performance/homeworld-draw-2026-11-30/README.md) attributes 96.4% of seam and 97.1% of corner slow-frame draw wall time to the main world and shadow passes. A separate function probe identifies section bounds as the largest of four measured geometry operations. The next rendering experiment should reuse section-local bounds across passes and frames, recheck the frustum results at the seam, corner and pole, and repeat the same three-process comparisons. The corner update and stream settling gates also remain open. The first of those optimizations landed on 2026-12-01: the [seam re-measurement](performance/homeworld-seam-2026-12-01/README.md) records draw p95 at 10.560 ms and frame p95 at 17.925 ms against the same 8.0 and 16.7 ms budgets, with the geometry probe showing section bounds down from 5.741 to 1.256 ms in the main pass. Both budgets still fail, and the record explains the two follow-up attempts that were measured and reverted.

Repeat frame-time, memory, queue and saturation measurements on the same machine
and scenes. If a budget fails, record the deficit and stop rather than changing
capacity silently. Update `STATUS.md`, record the M5 evidence here and commit the
complete G4 closure.

Freeze the same-host baseline before tuning. Use three runs per acceptance scene and
the median report; keep the raw key/value reports plus the summary table in
`docs/performance/`. Add process peak RSS to the perf report before collecting
the final evidence. The following gates are fixed for M5:

| Gate | Budget |
|---|---|
| CPU frame p95 at 1280x720, render distance 12 | `<= 16.7 ms` |
| CPU update p95 / draw p95 | `<= 8.0 ms` each |
| Mesh upload p95 | `<= 2.0 ms` |
| GPU frame p95 when supported | `<= 16.7 ms` |
| Stream settle after focus stops | `<= 300 frames` |
| Synchronous mesh rebuilds | `0` |
| Generation/mesh queue peaks | no greater than configured capacities |
| Queue-full events after warmup | recorded separately; no sustained generation or mesh queue-full state during accepted samples |
| Local surface gaps at each settled point | `0` outside an explicitly saturated observation |
| Same-scene regression versus frozen same-host baseline | p95 frame/upload time `<= 5%`; peak estimated mesh bytes and peak RSS `<= 10%` |
| Repeated-route resource growth | final estimated mesh bytes within `5%` of the repeat checkpoint |

Acceptance scenes must include a face center, a saturated corner and a pole at
render distance 12, plus the lower-distance matrix cases. Seam and pole scenes
must also record CGA structure presence so performance is measured on the final
consumer workload, not the M5.3 terrain-only fallback. Add queue-full,
generation-cancel and upload-deferral event counts to the performance report
before collecting evidence. If GPU timing is
unavailable on the test host, record it as unavailable rather than as a pass;
CPU, queue, memory and settle gates still apply.

Exit evidence records frame time, process RSS, estimated mesh bytes, pending mesh
snapshot bytes, requested/admitted/ready/drawn counts, saturation and queue peaks
plus queue-full/cancel/deferral events and CGA structure presence from the same
machine and scene. A failed budget is a G4 result, not permission
to enlarge the 625-slot capacity or disappear saturation behind a larger radius.

### M6: close G5

#### M6.0: remove the Homeworld activation gate

Completed in `0dc3ede`. Normal creation, debug travel and V30 restoration use
surface policy. The CLI rejects the retired cube command. `surface debug home`
returns to the Homeworld. Debug travel checks local readiness up to eight
times. Its progress tracker cannot reconstruct a discarded world. V30 loading
has a separate rollback transaction.

#### M6.1: enforce consumer boundaries

Completed in `890cffa`. The scanner covers gameplay, ecology, presentation and
application sources. Only exact diagnostic, composition and save exceptions
remain. The isolated fixture accepts `SurfaceAddress` and rejects concrete
topology identifiers, cube chunk keys and map lookup. The scanner and
`make test-architecture` both exited 0.

#### M6.2: delete Homeworld-only legacy paths

Completed in `32aa072`. The map adapter requires a planet snapshot.
`make test-one TEST=test_surface_contract` exited 0 for the retired Homeworld
and mismatched planet contract cases. `7a0315a` fixed two leaking test
fixtures and moved the normal comparison region below the wall and horizon.

The extra Homeworld contact replay exposed a rejected body ID of zero, missing
fluid replay on cube publication and solidification through map edits. `9e3a51c`
restored those paths and kept lava out of water-bearing air cells. The replay
uses distinct physical walls and vents. It compares saved heat, reaction credit
and water volume before continuing through unloading and cooling. The V30
flower test freezes simulation before load so the water cannot flow away during
streaming. Both the cell and loaded total must match the saved volume.

#### M6.3: finish DSL and documentation truth

The DSL guide, debug recipes, architecture overview, ADRs, contract, roadmap
and current status now use the normal Homeworld route. Earlier dated entries
retain their original commands as historical evidence. Planet migration and
removal of its map adapter are deferred.

#### M6.4: run the final migration gate

The 2026-12-13 audit covers runtime changes through `9e3a51c` and the
documentation in `892cb91`. The following artifacts are local to
`.review/u8-verify/`. Each graphics log names its isolated scene directories.
The performance evidence is versioned separately under M5.4.

| Command | Exit | Evidence |
| --- | ---: | --- |
| `make -j10 test` | 0 | `final-normal.log` |
| `make -j8 test-clean-root` | 0 | `final-clean.log` |
| `make -j10 test-sanitize` | 0 | `final-sanitize.log` with ASan, leak detection and UBSan |
| `make -j8 components plugins test-architecture test-headers test-cube-save-reload test-surface-cube test-debug-cli test-debug-stdin-protocol test-dsl-authority test-benchmark-invariants` | 0 | `final-extra.log` |
| `make -s benchmark-chunks` | 0 | `benchmark.log` for invariants only |
| `python3 scripts/coupling-report.py` | 0 | `final-coupling.log` |
| `make test-one TEST=test_save_io` | 0 | `final-save.log` |
| `make test-one TEST=test_surface_contract` | 0 | `contract.log` |
| `make test-one TEST=test_cube_generation` | 0 | `column.log` |
| `make test-one TEST=test_fluid_cube` | 0 | `fluid.log` |
| `make -j8 voxelcraft test-one TEST=test_lava` | 0 | `lava2.log` |
| `make test-e2e` | 0 | `recheck-e2e.log` includes debug graphics and both V30 fresh-process routes |
| `make test-v30-cell-reload-e2e` | 0 | `cell-final.log` |
| `make test-polar-e2e` | 0 | `final-test-polar-e2e.log` |
| `make test-surface-topology-e2e` | 0 | `final-test-surface-topology-e2e.log` |
| `make test-cube-fluid-face-edge-e2e` | 0 | `final-test-cube-fluid-face-edge-e2e.log` |
| `scripts/run-scene.sh volcano_menu` | 0 | `final-menu.log` |
| `bash tests/test_volcano_e2e.sh build/normal/voxelcraft volcano_water_contact` | 0 | `water-visible.log`, `water-visible/` and `visible.jpg` |
| `make test-cube-surface-matrix-e2e` | 0 | `serial-test-cube-surface-matrix-e2e.log`, `matrix-summary.tsv` and `seam-summary.tsv` |
| `make docs-probe` | 0 | `serial-docs-probe.log` |
| `make check-docs` | 0 | `final-docs.log` |

**Gate decisions.** G1 passed the gameplay and geometry replays. G2 passed V30
round trips, rollback and rejection checks. G3 passed the consumer tests,
including cross-face water, contact, tree generation and CGA. G5 passed the
architecture, build, documentation and Hyprland gates. G4 failed at the time of
this audit and later passed in P4. The graphics matrix covers visual and functional
behavior and does not supersede the performance measurements.

The original contact replay exited 3 at an unloaded wall (`water-before.log`).
The body-zero assertion failed before the fix (`lava-before.log`). The first
post-fix `make test-e2e` exited 2 at the flower check (`final-test-e2e.log`).
The diagnostic replay recorded 128 units loaded after the water left the
flower (`cell-before/`). Pausing before load preserved all 128 units in the
flower (`cell-paused/`). The complete rerun passed without weakening the
volume check. The first graphics batch was interrupted with exit 130 after
the matrix printed its summary.

The architecture check limits backend references in consumers. The include
report still shows mutual dependencies between ecology and space and between
space and world. Splitting those interfaces remains separate work.

## 5. Deferred work

The following is not part of this plan:

- migrating planets to cube-grid;
- deleting the legacy adapter while planets still use it;
- choosing a new coverage capacity or layered-LOD architecture;
- preserving or migrating V29 worlds;
- expanding unrelated weather, ecology, building or gameplay scope.

Planet migration and final legacy removal should start from the shared surface
contract and reuse the Homeworld acceptance evidence, not fork it.

## 6. Verification and execution protocol

- Every stage starts by reproducing its current failing behavior with the
  project DSL or `--debug-*` options. Missing diagnostics are added through the
  DSL and documented in `docs/debug-dsl.md`; do not use compositor control
  commands to bypass the project's test surface.
- Every stage records HEAD, commands, exit status, focused test names and
  artifact paths in its commit or linked evidence.
- A stage is not complete until its code, tests, diagnostics, current-state
  entry and execution-plan evidence land together. Commit each numbered
  substage separately; do not combine adjacent M4-M6 tasks.
- Code stages run focused tests, `make test`, `make test-architecture` and
  `make check-docs`. DSL changes additionally run `make docs-probe`,
  `make test-debug-cli` and `make test-debug-stdin-protocol`.
- Graphics stages run the Hyprland E2E targets and store deterministic scenes,
  not only interactive observations.
- The final G5 gate runs `make test-sanitize`, `make test-headers`,
  `make test-e2e`, `make test-cube-save-reload`, the surface-topology and polar
  E2E targets, and the debug-graphics E2E target.

