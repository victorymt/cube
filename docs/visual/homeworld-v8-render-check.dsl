# Homeworld, north woods to headland. Angles in radians, heights above terrain.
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
surface address 0 1871 1807 2 2.85 -0.35
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let side = debug.frame + 120
wait until debug.frame >= side timeout 240
wait until debug.frame >= 600 timeout 900
screenshot
render debug albedo
wait until debug.frame >= 620 timeout 100
screenshot
render debug shadow
wait until debug.frame >= 640 timeout 100
screenshot
exit 0
