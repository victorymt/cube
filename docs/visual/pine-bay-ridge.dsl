# Ridge above Pine Bay looking inland towards the mountains.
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
surface address 0 1871 1807 27 0.09 -0.16
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let ridge = debug.frame + 120
wait until debug.frame >= ridge timeout 240
screenshot
exit 0
