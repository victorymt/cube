# Status

Gameplay evidence through **2026-12-15**. The [documentation index](docs/README.md) links to the contracts and guides. The [verification log](docs/history/verification-2026-12-13.md) preserves the individual runs, including failures and later retests.

## Current work

**Match the cracked rock to terrain lighting, shadows and water.** The [coastal prototype](docs/visual/pine-bay-rock-lod.jpg) now switches between baked near and distant meshes in [debug replay](docs/visual/pine-bay-rock-lod.dsl). The [image checks](tests/test_micro_rock_e2e.py) matched the expected detail at all five stops on the out-and-back route. The [corner recheck](docs/performance/corner-2026-12-15/README.md) passed the focused budget on December 15. Windmills appear on exposed ledges. The [Pine Bay replay](docs/visual/pine-bay-windmill.dsl) and [in-game clip](docs/visual/pine-bay-windmill.mp4) show the rotating sails. Follow the [landscape plan](todo/12-natural-landscapes.md#v8-之后的优先级) for the next asset decisions.

Normal play retains V8 rocks. The [V9.0 comparison](docs/performance/rocks-2026-12-13/README.md) favored offline meshes for static cracked rocks. GPU traversal remains a debug experiment.

## Open blockers

| Scope | Finding | Next check |
| --- | --- | --- |
| Landmark expansion | The earlier CPU overrun did not recur. The archived windmill binary exceeded the upload budget. Current settling took four more frames than the baseline, outside its three-frame spread. | Recheck upload and settling at the seam and corner and on the repeated route when adding landmarks. |
| Cube streaming diagnostics | The map-based `stream audit` can report missing Homeworld chunks incorrectly. | Compare physical coverage and rendering from the same observation using the [streaming diagnostics](docs/debug-dsl.md#streaming). |

## Developer tools

The [developer CLI](docs/development.md#developer-cli) checked all 76 shipped scene files offline. A hidden Wayland `volcano_menu` replay produced two capture pairs, a frame trace and a reproduction bundle.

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
