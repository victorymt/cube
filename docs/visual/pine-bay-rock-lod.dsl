# Pine Bay shale ledge. Approach the rock from beyond the far threshold.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
hud debug off
view first
view distance 8
weather damage off
weather force clear 0 36000
world time 0.5
fly on
surface address 0 1858 1830 2 3.14 -0.83
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
teleport 242.6 85.4 275.2 3.141593 -0.34
wait until render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait until debug.frame >= 280 timeout 360
assert render.window_isolated && stream.cube.local_terrain_ready
render rock lod final 241.1 83.25 269.5 3 1
teleport 250 90 286 -2.68 -0.39
wait until stream.cube.local_terrain_ready timeout 360
screenshot
teleport 248 88 282 -2.69 -0.38
wait until stream.cube.local_terrain_ready timeout 360
screenshot
teleport 242.6 85.4 275.2 3.141593 -0.34
wait until stream.cube.local_terrain_ready timeout 360
screenshot
teleport 248 88 282 -2.69 -0.38
wait until stream.cube.local_terrain_ready timeout 360
screenshot
render rock off
exit 0
