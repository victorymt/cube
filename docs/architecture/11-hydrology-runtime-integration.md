# Hydrology Runtime Integration

## Boundary

The hydrology runtime in `src/world/hydrology_runtime.[ch]` is a bounded,
process-level bridge for the currently active surface. It deliberately sits
above voxel `FluidUpdate`: voxel fluids preserve local block gameplay, while
this solver tracks catchment-scale water, soil, groundwater, runoff and
sediment for climate feedback.

## Spatial and temporal budget

One canonical 128x128 map region is active at a time. The region is sampled on
a 32x32 grid with 4 metre cells. The binding identifies both the tile and its
surface region. When a tile spans a cube seam, switching to its other face
resets the solver and advances the input generation, even if the tile coordinates
stay the same. Rebinding the same tile and face preserves the solver. The
runtime uses a fixed step and an accumulator with a bounded catch-up count;
render frames never mutate solver state directly.

## Inputs and feedback

Each coarse cell receives terrain elevation, soil depth and weather
precipitation. The solver advances surface water, groundwater, soil storage,
runoff and sediment. `WeatherFieldSampleAtWorldTime` supplies normalized rain
intensity, converted to metres per second. The resulting local feedback is
provided to `LocalClimateEvaluate`, affecting humidity, wetness, drought and
regime classification while preserving legacy behaviour when no hydrology
sample is active.

The runtime keeps terrain coordinates and weather input state in the game
hydrology bridge. Terrain is refreshed in bounded batches after an edit. Natural
weather refreshes at most 32 of the 1024 precipitation cells per simulation
step and finishes a pass before starting the next one; this prevents a moving
time bucket from starving the final rows. Forced or manual weather is spatially
uniform, so its precipitation rate is written to the full grid in one pass.
The fixed-step solver continues to consume the cached rates every step.

## Persistence

`WORLD_SAVE_FORMAT_V22` introduced a magic/version-checked hydrology payload
after radiation and before map markers. V30 is the only accepted world format.
Its version 3 hydrology payload stores a representative map cell with the region
handle. After load the plugin can query the same cell without searching the tile.
Older saves containing a version 2 hydrology payload are rejected. Historical V18-V21 reset behavior remains covered
by standalone subsystem tests. Corrupt retained payloads fail transactionally;
the world loader rejects trailing bytes.

## Diagnostics and limits

The Debug DSL exposes active state, canonical region, step count, water and
sediment totals, and the player's cell feedback. Current limits are intentional:
there is no global river network, ocean transport, snowpack, lateral
groundwater solver, or off-screen catchment integration. Those belong to a
future regional/global hydrology stage; the bounded bridge is the realistic
runtime seam needed before connecting nutrient ecology and fire suppression.

## Evidence

- `tests/test_hydrology_runtime.c` covers binding, fixed-step/catch-up,
  feedback, round-trip state and corruption rejection.
- `tests/test_game_save_spherical.c` covers V22 payload routing, legacy reset,
  truncation and trailing-byte handling.
- DSL and graphical E2E checks wait for `hydrology.active` and assert canonical
  region continuity across a teleport and a save/load cycle.
- The DSL exposes weather-pass cursor, pending-cell, completed-pass and input
  CPU fields so a performance trace can distinguish sampled cells from reused
  precipitation inputs.
