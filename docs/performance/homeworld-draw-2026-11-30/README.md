# Homeworld seam and corner draw time, 2026-11-30

The largest measured geometry cost was computing section bounds. The main world pass called `SurfaceChunkRenderBounds` 4,252 times per frame at the seam and 3,686 at the corner. The two scenes spent 5.741 and 5.010 ms per frame there in a separate function-timing experiment. The control exceeded the 8 ms draw budget at both sites.

## Stationary workload

All runs used the same Ryzen 9 7845HX host, Hyprland session, 1280×720 window, Medium quality and effective view distance 12. The seam used seed 1234 and the corner seed 3. Each series alternated the two sites three times, starting a fresh process for every replay, with 120 warmup frames and 600 measured frames. Each scene checked the dungeon wall, local terrain readiness and positive main submissions. The seam also checked the wall on the adjacent face. The final snapshots requested 942 and 1,342 columns respectively and admitted 625 at both sites. Neither site recorded 30 consecutive idle frames by frame 720.

The uninstrumented control at revision `5d10a5c` includes ground cover. The `timed` binary adds the slow-frame clocks at revision `9ac758e` on the same source base. The two binaries have SHA-256 digests `53dcf2b5d59a0e0ca8f3c0f4fdfeb91c31146b1447f1becace840503ee92b2e2` and `8913ad349861d5047cef921b61059dd60ed3bc979647aed5219d3e59f5f4aac1`. The earlier [seven-site baseline](../homeworld-cga-2026-11-30/medians.tsv) predates ground cover.

| Site | Build | Frame p95, ms | Update p95, ms | Draw p95, ms | Upload p95, ms | GPU world p95, ms |
|---|---|---:|---:|---:|---:|---:|
| Seam | Control | 23.616 | 7.631 | 16.240 | 0.448 | 4.539 |
| Seam | Timed | 23.468 | 7.522 | 16.176 | 0.352 | 0.428 |
| Corner | Control | 26.694 | 9.340 | 17.679 | 0.461 | 7.655 |
| Corner | Timed | 26.485 | 9.238 | 17.486 | 0.469 | 7.647 |

Each entry is the median of three per-process p95 values. Draw medians differed by 0.064 ms and 0.193 ms between builds. The seam GPU readings varied across runs. The `base-*` and `timed-*` key/value files contain the original collector report followed by the final capture fields and inspected cells. [Medians](medians.tsv)

## The same slow frames

Each run contributed 31 complete frames at or above its unrounded draw p95, including the threshold frame. The table pools the 93 selected frames per site. Each stage shows mean wall time and mean main-thread CPU time measured between the same pair of markers. Draw and update use the existing monotonic wall-clock budget. GPU timing covers the world pass and is asynchronous. [Eight stages for every run](slow-draw.tsv)

| Site | Slow draw wall, ms | Main world wall / CPU, ms | Shadow wall / CPU, ms | Main + shadow share of draw wall | EndDrawing wall, ms | Resource stats wall, ms |
|---|---:|---:|---:|---:|---:|---:|
| Seam | 16.433 | 9.931 / 9.867 | 5.903 / 5.859 | 96.4% | 0.200 | 0.118 |
| Corner | 17.831 | 10.772 / 10.695 | 6.538 / 6.487 | 97.1% | 0.205 | 0.114 |

## Geometry within the passes

An initial gprofng experiment reported that its profiling interval timer had been disabled during both replays. We discarded those function percentages. Six fresh runs used a separately linked [function probe](draw-probe.c). It times the direct admission, draw-distance, section transform and bounds calls inside `DrawWorld` and `DrawWorldShadowMap`. The distance operation includes its internal admission check. Each wrapper pauses the outer measurement context during the call to avoid double counting. There are two additional clock reads per measured call. These numbers describe all 600 sample frames and include instrumentation overhead. Medium quality updates shadows every second frame. [Per-run counts and times](geometry.tsv)

| Site and pass | Bounds calls per sample frame | Bounds, ms | Transform, ms | Admission, ms | Distance, ms | Whole pass, ms |
|---|---:|---:|---:|---:|---:|---:|
| Seam main | 4,252 | 5.741 | 1.565 | 0.661 | 1.453 | 10.556 |
| Seam shadow | 682.5 | 0.927 | 0.257 | 0.335 | 0.722 | 2.952 |
| Corner main | 3,686 | 5.010 | 1.379 | 0.616 | 1.406 | 10.576 |
| Corner shadow | 832 | 1.134 | 0.317 | 0.314 | 0.698 | 3.297 |

Each timing is the median of the three per-run means. `SurfaceChunkRenderBounds` calculates the physical footprint from the center and four corners of the column and expresses the bounds in the section anchor frame. The inputs depend on the cube key and section height. Camera movement changes the subsequent transform into camera-local space. Both passes recompute these bounds before frustum culling.

The next experiment should cache the section-local center and radius for each cube key and section height. Verify the cached values when a slot is reused and after a world reload. Compare main and shadow culling, wall visibility and silhouette at the seam, corner and pole before repeating the fixed-camera measurements. The corner's update p95 and both sites' settling failures need separate measurements.

## Replay

From the repository root in the Hyprland session, build `voxelcraft`. Run the archived DSL in isolated directories. The scene runner defaults to 1280×720. The collector writes the eight-stage breakdown without a debug trace.

```bash
make -j4 voxelcraft
record=docs/performance/homeworld-draw-2026-11-30
runs=$(mktemp -d)
for repeat in 1 2 3; do
    for site in seam corner; do
        scripts/run-scene.sh --no-trace --timeout 240 --scene-file "$record/$site.dsl" \
            --run-dir "$runs/$site/run$repeat" || exit 1
    done
done
```

For function timings, link the same normal-build objects with GNU ld wrappers. Repeat the loop with `--binary "$runs/draw-probe"` and fresh run directories. Each `game.log` contains one `DRAW_PROBE` line per pass with the count and mean wall time over the 600 frames.

```bash
cc -O2 -std=c11 -pthread -Isrc -Ibuild/raylib/raylib-6.0/src "$record/draw-probe.c" \
    -Wl,--wrap={DrawWorld,DrawWorldShadowMap,ChunkWithinCoverageAdmission,ChunkWithinDrawDistance,SurfaceChunkRenderTransform,SurfaceChunkRenderBounds} \
    -Wl,--start-group build/normal/modules/*.a -Wl,--end-group \
    build/raylib/raylib-6.0/src/libraylib.a -lwayland-cursor -lwayland-egl -lwayland-client \
    -lxkbcommon -lX11 -lGL -lm -pthread -ldl -lrt -o "$runs/draw-probe"
```
