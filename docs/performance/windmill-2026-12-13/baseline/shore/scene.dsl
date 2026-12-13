# Pine Bay. Return to the same cliff after evicting the coast.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
assert render.window_isolated
hud debug off
view first
view distance 8
weather damage off
weather force clear 0 36000
world time 0.5
fly on
surface address 0 1874 1810 26 .9 .04
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let startPerf = debug.frame + 150
wait until debug.frame >= startPerf timeout 180
stream profile
wait until perf.report_written timeout 1800
assert render.window_isolated && stream.cube.local_terrain_ready && render.coverage.main_drawn_sections > 0
screenshot
exit 0
