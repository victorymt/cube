# Pine Bay. Visit the natural shelf, leave the area and return to the same rock.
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
surface address 0 1858 1830 2 3.14 -0.83
wait until stream.surface_ready && stream.cube.available timeout 1800
teleport 219 85 258 3.141593 -0.4
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 150
stream profile
wait until perf.report_written timeout 1800
assert render.window_isolated && stream.cube.local_terrain_ready && render.coverage.main_drawn_sections > 0
screenshot
exit 0
