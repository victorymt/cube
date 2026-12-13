# Homeworld, north woods to headland. Angles in radians, heights above terrain.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
hud debug off
view first
view distance 8
weather damage off
weather force heavy-rain 0.9 36000
world time 0.5
fly on
surface address 0 1871 1807 2 2.85 -0.35
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let side = debug.frame + 120
wait until debug.frame >= side timeout 240
stream profile
wait until perf.report_written timeout 1800
assert stream.cube.local_terrain_ready
assert render.coverage.main_drawn_sections > 0
assert render.coverage.main_water_draws > 0
screenshot
exit 0
