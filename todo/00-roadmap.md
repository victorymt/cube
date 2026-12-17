# Voxelcraft world expansion roadmap

Use this index to find plans, acceptance criteria and dated stage records. For active work and unresolved issues, see [STATUS.md](../STATUS.md). For individual test runs, see the [verification log](../docs/history/verification-2026-12-13.md).

## Homeworld visual roadmap

| Topic | Plan or evidence |
| --- | --- |
| World foundations | [世界基础完善与游戏体验重构，V10.1 到 V12](17-world-foundations.md) |
| Planetary scale | [行星尺度重构、分阶段依赖与旅行验收](16-planetary-scale.md) |
| Distant terrain | [Shared voxel data, stable shorelines and flight acceptance](14-distant-voxel-lod.md) |
| Runtime foundations | [U0–U8 rendering, residency and simulation boundaries](11-runtime-visual-upgrade.md) |
| Landscape and asset sequence | [V0–V8 natural landscapes](12-natural-landscapes.md) and [priorities after V8](12-natural-landscapes.md#v8-之后的优先级) |
| Animated landmarks | [Windmill replay](12-natural-landscapes.md#风车复拍) and [corner measurements](../docs/performance/windmill-2026-12-13/README.md) |
| Subdivided blocks | [Natural wood and shared shapes](15-subvoxel-system.md), [Pine Bay harvest](../docs/visual/pine-bay-tree.jpg) and [interactive cross sections](../docs/subvoxel.html) |
| Microvoxels | [V9.0 rock experiment](../docs/performance/rocks-2026-12-13/README.md), [integration criteria](13-microvoxels.md#阶段与工作量) and [editing and persistence](13-microvoxels.md#交互与存档) |
| Acceptance | [G4 budgets](../docs/cube-migration-execution-plan.md#m54-close-coverage-and-performance-evidence) and [performance archive](../docs/performance/README.md) |

## Scope inventory

The [migration plan](../docs/cube-migration-execution-plan.md) defines the Homeworld gates. The [cube contract](../docs/cube-contract.md) owns version numbers, identities, ownership and capacity. The [early activation plan](../docs/cube-activation-plan.md) records the original proposals.

| Scope | Implementation and acceptance records |
| --- | --- |
| Drainage, lakes, river terraces and deposits | [Landform design](../docs/geographic-landforms-design.md), [planet strategies](../docs/landform-planets.md) and [quality fixtures](../docs/landform-quality.md) |
| Polar coverage | [Legacy grid limits](../docs/cube-contract.md), [six-face visual matrix](../docs/performance/cube-surface-matrix-2026-11-10.md) and [performance limits](../docs/cube-migration-execution-plan.md#m54-close-coverage-and-performance-evidence) |
| Cube-grid foundations | [Generation queue](../docs/surface-cube.md#runtime-stage-1-generation-queue-adapter-2026-10-14), [edits and admission](../docs/surface-cube.md#runtime-stage-2-cube-edits-and-column-admission-2026-10-14) and [mesh projection](../docs/surface-cube.md#runtime-stage-3-physical-admission-and-mesh-projection-2026-10-14) |
| Player movement, picking and wall geometry | [M2 core loop](../docs/cube-migration-execution-plan.md#m2-close-g1-core-cube-loop) |
| Surface identity and persistence | [V31 save contract](../docs/surface-cube.md#topology-and-save-contract-v32) and [volcano state](../docs/architecture/18-volcano-preview.md#state-and-persistence) |
| Cross-face fluid and vegetation | [M4.2 fluid](../docs/cube-migration-execution-plan.md#m42-enable-cube-fluid) and [water/plant stages](#waterplant-cell-work) |
| Structures and courtyard generation | [CGA voxel grammars](../docs/architecture/19-cga-voxel-grammar.md) |
| Coriolis terrain bias | [Physics boundary](../docs/landform-planets.md) |

## Completed stage records

Completion applies to the scope tested in each record. The original polar protocol checks covered input and traversal. The later visual matrix measured terrain coverage separately.

| Stage | Scope | Acceptance record |
| --- | --- | --- |
| 01 | Local climate and weather foundation | [01](01-climate-weather-foundation.md) |
| 02 | WMO cloud taxonomy and layered cloud fields | [02](02-cloud-taxonomy.md) |
| 03 | Tornado lifecycle, forces, debris, and presentation | [03](03-tornadoes.md) |
| 04 | Persistent wildfire, smoke, suppression, and recovery hooks | [04](04-wildfire.md) |
| 05 | Geological and biological block expansion | [05](05-block-expansion.md) |
| 06 | Tree and plant diversity with biome ecology | [06](06-tree-plant-diversity.md) |
| 07 | Global planetary topology and seamless traversal | [07](07-global-planetary-topology.md) |
| 08 | Cross-system integration, migration, and performance audit | [08](08-cross-system-integration.md) |
| 09 | Renderer, mesh, and simulation performance optimization | [09](09-performance-optimization.md) |
| 10 | Unified simulation clock and fixed-step scheduling | [architecture 00](../docs/architecture/00-simulation-clock.md) |
| 11 | Solar geometry, radiation balance, and conserved atmosphere | [architecture 01](../docs/architecture/01-radiation-balance.md) |
| 12 | Hydrology, groundwater, rivers, sediment, and erosion | [architecture 02](../docs/architecture/02-hydrology-model.md) |
| 13 | Multi-scale ecology, nutrient cycles, and off-screen populations | [architecture 03](../docs/architecture/03-ecology-nutrients.md) |
| 14 | Physics-driven wildfire, smoke, and supercell tornadoes | [architecture 04](../docs/architecture/04-hazard-physics.md) |
| 15 | Character, structure, and optional survival/social physics | [architecture 05](../docs/architecture/05-character-structure-physics.md) |
| 16 | Deterministic replay, graphics E2E, and performance gates | [architecture 06](../docs/architecture/06-deterministic-replay-and-ci.md) |

## Follow-on verification

Completed stages apply to the bounded scope and dated evidence in their records.
They do not certify later revisions or imply a full global simulation.

| Priority | Scope | Status and evidence |
| --- | --- | --- |
| P1 | Recheck polar graphics timeout and make E2E reply attribution reliable | Complete; [full graphics and independent 600-frame polar routes passed, 2026-09-19](../docs/architecture/15-polar-e2e-reliability.md); historical timeout not reproduced, stdin reply ordering corrected |
| P2 | Cross-system per-tick replay verification | Complete within the documented fixture/checkpoint scope; [92 regular and 92 sanitizer tests passed, 2026-09-19](../docs/architecture/14-cross-system-replay.md) |

## Water/plant cell work

The following work continues the water/plant cell model after the volume-based cell refactor. These local stage numbers are distinct from the long-term Stage 03 tornado record above. Current state is maintained in [STATUS.md](../STATUS.md).

| Water/plant stage | Scope | Execution | Detailed specification |
| --- | --- | --- | --- |
| 3 | Plant/water ecological coupling, flood tolerance, damage, and anchoring | Complete in M4.3 | [Water/plant stages 3–5](10-water-plant-cell-followups.md#stage-3-plantwater-ecological-coupling) |
| 4 | Deterministic terrain, water, shoreline-plant, and rooted-plant generation order | Complete in M4.4 | [Water/plant stages 3–5](10-water-plant-cell-followups.md#stage-4-deterministic-generation-order) |
| 5 | Unified cell persistence, save validation, and DSL inspection | Complete in M3 | [Water/plant stages 3–5](10-water-plant-cell-followups.md#stage-5-persistence-and-dsl) |

## Shared acceptance rules

- Add deterministic unit coverage for simulation rules and save migrations.
- Add DSL or `--debug-*` controls for runtime-only reproduction and inspection.
- Reproduce visual behavior in the running Hyprland build where applicable.
- Keep normal gameplay free from test-only behavior.
- Validate the stage with the narrow tests first, then the repository gates
  proportionate to the affected systems.
- Update the stage document with exact evidence and known limits before commit.
- Commit every completed stage separately; do not include `AGENTS.md`.
