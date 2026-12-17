# Terrain and mesh performance baseline

This is a **dated baseline record**, not a portable frame-time gate. The recipe
below is the only part of this page that stays current; every number is a
snapshot of the host it ran on, and elapsed times are only comparable within one
host and one session.

`benchmark-chunks` runs without a window. It excludes pilot collision and docking. For live flight, check `ship.waits` and `ship.contacts` with `ship.travelled` to distinguish a loading stop from a landing. For live GPU measurements, keep hidden and visible `window_mode` reports in separate directories.

The chunk benchmark samples fixed sections in terrain coordinates. Use `make test-one TEST=test_moving_frame` for a rotating deck or a change of reference frame. Its checks cover relative motion and precision, which the fixed section samples cannot measure.

The [photo replay](visual/planet-photo.dsl) moves the streaming centre while the player stays in place. Exclude the camera relocation and return frames when comparing ordinary flight.

The `lod-` diagnostic views synchronously generate a separate frozen sample. Exclude these frames from gameplay timings. The normal terrain counters do not describe this pass.

The chunk benchmark excludes the rolling backup window and distant terrain drawn by the presentation layer. Check `render.coverage.live_pending` and `render.coverage.far_pending` before measuring a settled view. Measure it with the Pine Bay scenes and include the GPU samples and instrumented draw counts.

Natural wood counts toward the solid mesh in exact and coarse sections. Flora submissions cover animated leaves or simplified crowns. Use the [Pine Bay flight](visual/pine-bay-tree.dsl) to check the appearance of both passes after a cut.

Windmill models also live outside the chunk mesh allocator. Each submission adds two solid draws and 2,976 triangles per pass. Check `render.windmill.visible` and `render.windmill.shadows` in the screenshot report alongside the solid counters. The two models are shared across sites.

Natural coastal rocks and `render rock lod final` share two indexed meshes outside the chunk allocator. Their triangles count toward solid submissions. Compare `render.coastal_rock.visible`, `previews`, `near` and `shadows` in the same screenshot report. See the [five-site measurement](performance/crag-2026-12-15/README.md).

Ship collision sweeps all candidate cells between consecutive poses. A stationary chunk benchmark excludes this work. Use the [pier](visual/planet-hull.dsl) and [rock vault](visual/planet-vault.dsl) replays when checking a change to flight collision.

Use the [return flight](visual/planet-cruise.dsl) to compare moving and stationary views. Check `ship.waits` and `ship.contacts` before attributing a short route to rendering. Low missing counts alone cannot establish that adjacent meshes meet.

The [maintenance convoy](visual/planet-convoy.dsl) shares a model across all three ships. Visible submissions contribute to solid scene counts. The chunk benchmark omits this traffic and the static monument geometry.

Fixed diagnostic views and `timed` use separate GPU resources. Use `render rock` with `stream profile` for full frames and a separate `timed` run for the sample. Keep its draw count, triangles and buffer bytes alongside the chunk counters. See the [DSL reference](debug-dsl.md).

Automatic waypoint flight may climb higher when the route passes a shelf. Record `ship.autopilot.phase` and `ship.autopilot.altitude` with the actual path. For a fixed view, wait for the sprint field of view to settle before collecting matching images.

Map zoom rebuilds terrain samples as the scale changes. In [the zoom scene](visual/planet-map-zoom.dsl) let `world.map_zooming` return to false before comparing the same chart. Keep chart and flight frames separate.

The [remote budget replay](visual/planet-far-budget.dsl) holds range and camera position fixed. Compare `render.coverage.far_cpu_tile_bytes` and `render.coverage.far_gpu_vertex_bytes` after both `far_pending` and `far_tickets` reach zero. These counters cover tile storage and vertex buffers. Worker scratch space, textures and driver allocations are outside those totals. The upload time limit is soft and applies only to publication.

For [vertical descent](visual/planet-landassist.dsl), compare views at matching `ship.approach.clearance` and `ship.land.phase`. A terrain wait can stop the ship above the pad. Check `ship.waits`, `ship.contacts` and `ship.approach.landing` together before counting a touchdown.

Record `ship.loadout` and `ship.mass_kg` when comparing flights. The [loadout replay](visual/planet-loadout.dsl) restores the same starting point before changing payload. Compare `ship.travelled` from brake application to rest at the same initial speed. Both starts wait for the terrain queues to drain. To check cold starts, capture before this wait and inspect the image alongside `render.coverage.far_pending` and `render.coverage.far_tickets`. The view can still have gaps while `render.coverage.far_missing` reads zero.

For the [geology replay](visual/planet-map-geology.dsl), separate the first survey of a new point from depth changes on the cached column. When zooming without a pin, wait for `!world.map_zooming` before comparing readings at the new centre. A missing layer leaves `world.map_sampled` false.

For a cold distant view, create an empty directory and set `XDG_CACHE_HOME` to its absolute path before launching the game. Repeat with the same directory for a warm view. At each capture, `render.coverage.far_cached` counts the currently eligible tiles that came from disk. A tile can appear in several frames, so adding the counts would overstate cache reads.

A single rendered frame can contain several physics steps. Compare input edges with rendered frames and sustained thrust with simulated time. The [landing replay](visual/planet-landassist.dsl) deliberately pauses during descent.

In the [3D chart replay](visual/planet-map-relief.dsl), `world.map_rasters` counts complete terrain grids and `world.map_projections` counts redraws of the relief texture. Orbiting the map changes only the second count. Wait for `!world.map_zooming` and a drawn frame before comparing counts across zoom levels. Both counters reset when the chart closes.

## Recipe
After changing Homeworld relief, capture fresh runs on both revisions. A fixed seed can now place the same chunk on a cliff or a reef, changing the geometry in the workload.


```sh
for run in 1 2 3; do
    make -s benchmark-chunks |
        awk -F= '/^(median_total_ms|p95_total_ms|mesh_snapshot_bytes|solid_vertices_per_chunk|solid_vertex_reduction_percent|sync_rebuilds)=/ { print $1 "=" $2 }'
done
```

The benchmark prints its own `seed`, `rounds`, and `chunks_per_round`, so read
those instead of trusting the numbers below. As of 2026-10-24 it reports
`seed=1448040515`, `rounds=20`, `chunks_per_round=8`.

On 2026-11-13 the same recipe reported `median_total_ms=53.545`,
`p95_total_ms=61.116`, `solid_vertices_per_chunk=2187.8`, and
`sync_rebuilds=0` on the then-current host.

After the P3 actor-motion move, the same recipe reported
`median_total_ms=53.287`, `p95_total_ms=53.845`,
`solid_vertices_per_chunk=2187.8`, and `sync_rebuilds=0`.

After the P4 Player state/fixed-step work, the same recipe reported
`median_total_ms=52.787`, `p95_total_ms=53.726`,
`solid_vertices_per_chunk=2187.8`, and `sync_rebuilds=0`.

After adding Player state to the integration replay checkpoint, the same
recipe reported `median_total_ms=53.143`, `p95_total_ms=53.567`,
`solid_vertices_per_chunk=2187.8`, and `sync_rebuilds=0`.

After moving environment sampling into the world query layer, the same recipe
reported `median_total_ms=53.372`, `p95_total_ms=53.678`,
`solid_vertices_per_chunk=2187.8`, and `sync_rebuilds=0`.

After adding the P6 rule/frame foundation, the same recipe reported
`median_total_ms=52.669`, `p95_total_ms=53.218`,
`solid_vertices_per_chunk=2187.8`, and `sync_rebuilds=0`.

After connecting gravity rules to environment samples, the same recipe reported
`median_total_ms=53.798`, `p95_total_ms=54.499`,
`solid_vertices_per_chunk=2187.8`, and `sync_rebuilds=0`.

After adding cross-frame point APIs, the same recipe reported
`median_total_ms=53.306`, `p95_total_ms=53.565`,
`solid_vertices_per_chunk=2187.8`, and `sync_rebuilds=0`.

After connecting runtime rules to Player environment consumption, the same
recipe reported `median_total_ms=54.232`, `p95_total_ms=55.710`,
`solid_vertices_per_chunk=2187.8`, and `sync_rebuilds=0`. The test manifest and
runtime rule path changed; the chunk mesh benchmark closure and semantic
invariants did not.

After adopting the save-local frame boundary, the test manifest added the world
frame source to the save test closure. The same recipe reported
`median_total_ms=53.687`, `p95_total_ms=55.387`,
`solid_vertices_per_chunk=2187.8`, and `sync_rebuilds=0`; the benchmark source
closure and invariants remain unchanged.

After extracting ordinary ground locomotion from the Player controller, the
test manifest gained a focused actor-locomotion closure. The same recipe
reported `median_total_ms=53.526`, `p95_total_ms=54.383`,
`solid_vertices_per_chunk=2187.8`, and `sync_rebuilds=0`; the benchmark source
closure and invariants remain unchanged.

After unifying ground/water/space/floating Player motion, the test manifest
gained a mode-pipeline closure. The same recipe reported
`median_total_ms=53.500`, `p95_total_ms=58.018`,
`solid_vertices_per_chunk=2187.8`, and `sync_rebuilds=0`; the benchmark source
closure and invariants remain unchanged.

## Semantic invariants

The December 16 run used the normal build on an AMD Ryzen 9 7845HX. This CPU benchmark uses the map height function without opening a window. With the new continents all eight original centres sample seabed at −1,952 to −1,949 m. Retain these samples and add eight spread across the coast, highlands and a deep trench. The benchmark now prints the centre height of each section. The workload has changed, so timings from the eight-section run are historical.

Three independent processes gave the same counts on the 16-section workload. Each snapshot used 8,192 bytes. Solid meshes averaged 1,270.9 vertices per section, compared with 5,656.5 when merging was disabled, a reduction of 77.5%. The streaming counter read zero synchronous rebuilds. The [invariant check](../tests/test_benchmark_invariants.sh) pins three centre heights as well as the geometry counts.

The repeat with regional relief on December 16 reproduced these counts in three independent processes using the normal build on the same host. The second eight centres measured 90, 1,830, 395, −10,820, 627, 107, 420 and 2,006 m. This fixed sample misses the ice front and the flooded rift. Use [the regional replay](visual/planet-provinces.dsl) to inspect their vertical coverage.

## Samples

Two sample sets exist. They are not comparable to each other: different hosts,
different months, and the second ran after several terrain and volcano changes.

| Recorded | sample medians (ms) | snapshot bytes | solid vertices/chunk | reduction | sync rebuilds |
| --- | --- | ---: | ---: | ---: | ---: |
| 2026-08-24 | 37.376 / 37.460 / 37.928 | 8192 | 2187.8 | 68.5% | 0 |
| 2026-10-24 | 53.406 / 53.659 / 53.445 | 8192 | 2187.8 | 68.5% | 0 |

The 2026-08-24 p95 samples were 38.437, 39.116, and 40.837 ms; the 2026-10-24
p95 sample measured 57.414 ms. The median moved by about 42% between the two
sets. That is not evidence of a regression: the mesh emitter still produces the
same bytes and vertices, and the intervening commits changed terrain sampling
and volcano layering, so the comparison is a different workload.

Compare elapsed time only against a same-host three-sample run taken now; a
change over roughly five percent is worth investigating rather than treating as
a portable failure.

## Scope

`test_subvoxel` exercises the local shape store and its face visitor in isolation. `test_subvoxel_mesh` adds projection, triangle winding and atlas coordinates. `test_subvoxel_scene` covers ray hits, body sweeps, edits and reload. The chunk benchmark omits the separately drawn debug gallery, so its timings cannot establish the cost of subdivided geometry.

The benchmark exercises `BuildChunkMeshData` and the related mesh emitters. Capacity tests for dimension edits and fluid undo run separately; their fixtures and test-only edit limits do not affect these timings. The benchmark does not replace the planet generation, chunk streaming, runtime scheduler,
or input-event tests, which run separately. `mk/tests.mk` registers those test
closures alongside other unit tests; adding them does not change the benchmark's
source closure or semantic invariants. `make benchmark-chunks` is the CI
performance job.

It could not run at all from the volcano-mountain integration until 2026-10-24:
`mk/tests.mk` linked the benchmark without `PLANET_SURFACE_SRC`, so the target
failed to link. Anyone who "verified" performance in that window was measuring
nothing. See
[record 09](architecture/09-performance-optimization.md#architecture-chunk-performance-and-runtime-verification)
for the boundary that owns that gate.

M1 does not change the measured mesh path or benchmark closure. The new
`test_surface_contract` joins the normal `make test` sweep; the benchmark
invariants and its source closure remain unchanged.

The [monument test](../tests/test_monument.c) runs a sparse survey against the
terrain sampler. Its foundation samples belong to the surface contract and do
not enter the per-section mesh benchmark. Use the live renderer's
`render.coverage.monument_parts` and `render.coverage.monument_draws` to track
submitted boxes and meshes. Shadow draws have a separate counter. A single
mesh can include parts hidden behind the terrain.

The orbital deck is divided into 128 sectors. Each uses the same culling and
detail thresholds as a surface structure. Only the coarse layers remain
resident at long range. The terrain mesh benchmark excludes these draws.

M3 adds V30 save/cell reload tests to `mk/tests.mk` but does not alter the chunk
mesh benchmark closure. Re-run `make -s benchmark-chunks` only when changing mesh
generation or its source closure, not for save-format codec tests.

The 2026-11-11 cube-ray test closure adds `surface_geometry.c` to one unit-test
entry only. Re-running `make -s benchmark-chunks` after that manifest change
reported the unchanged invariant set (`mesh_snapshot_bytes=8192`,
`solid_vertices_per_chunk=2187.8`, `solid_vertex_reduction_percent=68.5`,
`sync_rebuilds=0`) with a 54.191 ms median and 55.170 ms p95 on this host.

The 2026-11-12 cube-native tree closure adds generation and E2E test entries but
does not change the benchmark's mesh source closure. Re-running
`make -s benchmark-chunks` reported the same invariant set with a 53.426 ms
median and 54.629 ms p95; fleet variants were 54.629 ms and 55.143 ms, and the
greedy CPU ratio remained 96.9%.

The chunk atlas test checks a full block beside a slab as well as beside an opaque cube. The mesh benchmark measures the resulting face counts.

The 2026-12-01 cube-site planner test closure adds `surface_topology.c` to the
`test_cga_voxel` entry so the planner test can validate face addresses. The
benchmark's own source closure is unchanged; re-running `make -s
benchmark-chunks` reported the unchanged invariants (`mesh_snapshot_bytes=8192`,
`solid_vertices_per_chunk=2187.8`, `solid_vertex_reduction_percent=68.5`,
`sync_rebuilds=0`) with a 54.237 ms median, 96.9% greedy CPU ratio and 96261.0
mesh CPU bytes per chunk.

Section generation now samples a chunk's columns once per job instead of once
per stage: the base template, the ground-cover pass and the section-coverage
sweep used to each walk the same 1024 columns. Measured through
`TerrainCubeGenerateChunkSection` on 49 chunks of a seed-1234 world, the section
path fell from 12.88 to 9.82 ms per chunk and from 3.20 to 2.44 ms per section
job; the whole-column path fell from 10.16 to 6.09 ms per chunk. Blocks are
unchanged: 9,495 sections across three seeds, six faces, a seam and a pole
compare byte-for-byte against the column job that generated them.

Section render bounds memoize the per-chunk face footprint on 2026-12-01. The
footprint -- a chunk's center direction and the angle to its farthest corner, four
corner conversions with no world state -- is 88% of `SurfaceCubeChunkBounds` (0.97
of 1.11 us) and a pure function of the face and chunk indices, so it never needs
invalidation. The renderer calls it once per visible section: 4,252 main plus 682
shadow calls per frame at the seam, over 625 chunks and ~13 sections each.

One memo entry per thread is enough. The render loop visits a chunk's sections
consecutively and both passes walk the same chunk list, so the natural locality is
"the same chunk as last time": 92.3% hit rate on that access pattern, against 99.0%
for a 4096-slot table that costs 192 KB and a sharing question for no measurable
frame-time gain. Measured through `SurfaceChunkRenderBounds`: 1.32 to 0.35 us per
call, 21.46 to 5.60 ms per frame over 16,250 calls. Bounds stay byte-identical on
every face, at both poles and across section heights, including an access order
that evicts the memo before every call.
