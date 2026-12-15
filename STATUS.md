# Status

Gameplay evidence through **2026-12-15**. The [documentation index](docs/README.md) links to the contracts and guides. The [verification log](docs/history/verification-2026-12-13.md) preserves the individual runs, including failures and later retests.

## Current work

**Pine Bay cliffs and shorelines.** The [same-camera comparison](docs/visual/pine-bay-voxels.jpg) shows the old view on the left and the new one on the right. The middle row shows the rock bands on the right headland. Coarse chunks preserve individual column heights and merge matching exposed rock layers. Beyond those chunks, the renderer estimates steps and shoreline materials from the existing five sampling grids. Distant steps have no collision or editable blocks. The [replay](tests/test_distant_terrain_e2e.py) checks for rock terraces and sand next to water across the bay.

**Pine Bay cloud flight.** The [comparison](docs/visual/pine-bay-cloud-flight.jpg) shows the previous sky on the left and the updated sky on the right. The [flight test](tests/test_cloud_flight_e2e.py) checks for a lingering white band in clear skies and horizontal stripes inside cumulus, then checks the view above the clouds and in rain.

**Varied Homeworld now draws distant terrain at every local view distance.** The [same-camera comparison](docs/visual/pine-bay-distance.jpg) shows the previous view on the left and the extended horizon on the right, looking inland, out to sea and along a cube face boundary. The [eight-capture test](tests/test_distant_terrain_e2e.py) checks that the far shore remains visible with the smallest local setting and after moving sideways.

**Clouds clear the Pine Bay headland in both replayed weather conditions.** The [comparison](docs/visual/pine-bay-clouds.jpg) shows the previous views on the left and the raised cloud layers on the right. The [altitude test](tests/test_cloud_altitude_e2e.sh) checks cloud clearance and visible sky beside the spire, along with the [fixed datum](docs/weather-simulation.md#cloud-altitude) across surface transitions.

**Pine Bay water reflects the coast and reveals the seabed through moving ripples.** The [comparison](docs/visual/pine-bay-water.jpg) pairs the previous water on the left with the new rendering on the right. The [replay](docs/visual/pine-bay-water.dsl) toggles a rock at the waterline so the [test](tests/test_water_surface_e2e.py) can check the reflection separately from the rock. Reflections fade to sky colour when the reflected object leaves the screen.

**Cracked rocks now appear on dry Homeworld coastal shelves.** The [Pine Bay replay](docs/visual/pine-bay-crag.dsl) and [six views](docs/visual/pine-bay-crag.jpg) show terrain lighting, shadows and rain. The last two views use a preview at the waterline. The [13-capture test](tests/test_coastal_rock_e2e.py) checks detail changes, support removal, undo, return travel and underwater rendering. The rocks are decorative and have no collision or independent save data.

The [five-site comparison](docs/performance/crag-2026-12-15/README.md) passed the seam, repeated route and both coastal sites. Investigate corner uploads before adding more landmarks. The [windmill replay](docs/visual/pine-bay-windmill.dsl) and [fixed mesh comparisons](tests/test_micro_rock_e2e.py) still pass. See the [landscape plan](todo/12-natural-landscapes.md#v8-之后的优先级).

## Open blockers

| Scope | Finding | Next check |
| --- | --- | --- |
| Terrain detail | [Three runs per version](docs/performance/voxels-2026-12-15/comparison.txt) exceeded relative CPU frame and mesh memory budgets at both sites. Only the high view had a CPU increase larger than baseline variation. | Reduce repeated work on distant tiles and measure the cost of exposed walls separately. |
| Landmark expansion | Corner upload p95 exceeded the relative budget in both runs. The second difference fell within baseline variation. | Compare upload batches at the corner. The final capture had no landmark draws. |
| Cube streaming diagnostics | The map-based `stream audit` can report missing Homeworld chunks incorrectly. | Compare physical coverage and rendering from the same observation using the [streaming diagnostics](docs/debug-dsl.md#streaming). |

The [coast](docs/performance/voxels-2026-12-15/candidate/side/scene.dsl) and [high view](docs/performance/voxels-2026-12-15/candidate/high/scene.dsl) ran in hidden 1280×720 Wayland windows on a [Ryzen 9 7845HX](docs/performance/voxels-2026-12-15/environment) and [RTX 5060 Laptop GPU](docs/performance/voxels-2026-12-15/gpu.csv). At effective distance 12 the high view's CPU frame p95 rose from 3.203 to 4.380 ms, with three-run ranges of 0.064 and 0.067 ms. Estimated peak mesh sizes rose from 36.31 to 58.71 MB there and from 35.52 to 49.32 MB on the coast at effective distance 10. Mesh sizes were identical across repeats for each build and site.

## Developer tools

The [developer CLI](docs/development.md#developer-cli) checked all 81 shipped scene files offline. A hidden Wayland `volcano_menu` replay produced two capture pairs, a frame trace and a reproduction bundle.

The batch runner replayed `volcano_menu` by name and by path in separate directories. CLI tests cover retry selection, test recommendations, cube edge transport and read-only V30 edit comparisons.

The CLI suite checked cleanup protections in temporary directories and parsed all seven editor snippet defaults. Node exercised generated completions and hover text against a VS Code API stub.

On 2026-12-15 the [scene runner](docs/debug-dsl.md) replayed `volcano_menu` on Wayland with an extra assertion before its final exit. Both captures produced reports. The [performance comparator](docs/performance-comparison.md) passed the synthetic regression tests, including missing samples and zero baseline spread.

The [G4 checker](docs/development.md#performance) reproduced all three archived V8 decisions. Focused checks reproduced both windmill corner budget failures. These checks reused the archived samples.

The [fixed frame delay](docs/debug-dsl.md#source-layout-and-statements) preserved the next command’s frame in a paired replay. The pause persistence test and all twelve [windmill captures](docs/visual/pine-bay-windmill.dsl) passed on Wayland. Intentional assertion and timeout failures reported both operands. The stdin session accepted the next assertion after an error.

## Activation target

Homeworld uses `cube-grid/1` for new worlds, debug travel and V30 loads. Planets use `legacy-map/1`. The loader rejects legacy Homeworld headers and pre-V30 files. See the [version and capacity contract](docs/cube-contract.md) and [save transaction rules](docs/decisions/ADR-003-save-format-and-transactions.md).

## Verified

The following results apply to the revisions tested on 2026-12-13. Keep [visible and hidden measurements](docs/performance-comparison.md#window-modes) separate.

| Stage | Evidence and limits |
| --- | --- |
| Homeworld migration | [M6.4](docs/cube-migration-execution-plan.md#m64-run-the-final-migration-gate) verified G1–G3 and G5, including V30 restore, rollback, polar and cross-face replays. [P4](docs/performance/p4-2026-12-13/README.md) later passed G4 on visible-window medians. |
| V8 landscapes | [Gameplay replay](tests/test_homeworld_v8_e2e.sh) covered [three spawns](docs/visual/homeworld-v8-spawns.jpg), walking, face crossings and edit recovery in a fresh process. The [hidden G4 matrix](docs/performance/motion-2026-12-13/README.md#最终结果) passed. Seam settling took a median of 293 frames with a range width of 3 against a 300-frame limit. |
| Windmill integration | The [four-site follow-up](docs/performance/windmill-2026-12-13/README.md) passed the shore, seam and repeated route. The [later corner recheck](docs/performance/corner-2026-12-15/README.md) covers one site. |

## Not verified

The windmill follow-up did not repeat the entire V8 matrix. Full coverage cannot be inferred from local terrain readiness or from all admitted columns reaching target detail. The [mesh benchmark](docs/terrain-performance.md) runs separately from `make test`.
