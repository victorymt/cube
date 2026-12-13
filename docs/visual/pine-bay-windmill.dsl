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
surface address 0 1884 1838 36 0.51 0.18
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let bay = debug.frame + 150
wait until debug.frame >= bay timeout 240
screenshot
surface address 0 1850 1793 5 -2.03 .1
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let edge = debug.frame + 150
wait until debug.frame >= edge timeout 240
screenshot
surface address 0 1874 1810 26 .9 .04
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let near = debug.frame + 150
wait until debug.frame >= near timeout 240
screenshot
let turn = debug.frame + 60
wait until debug.frame >= turn timeout 120
screenshot
pause on
let frozen = debug.frame + 25
wait until debug.frame >= frozen timeout 120
screenshot
let held = debug.frame + 50
wait until debug.frame >= held timeout 120
screenshot
pause off
weather force strong-wind 1 36000
let gale = debug.frame + 90
wait until debug.frame >= gale timeout 150
screenshot
let brake = debug.frame + 45
wait until debug.frame >= brake timeout 120
screenshot
weather force clear 0 36000
render debug shadow
let cast = debug.frame + 90
wait until debug.frame >= cast timeout 150
screenshot
let sweep = debug.frame + 65
wait until debug.frame >= sweep timeout 150
screenshot
render debug final
surface address 0 2330 2170 30 0 0
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
screenshot
surface address 0 1874 1810 26 .9 .04
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let back = debug.frame + 150
wait until debug.frame >= back timeout 240
assert render.window_isolated
screenshot
exit 0
