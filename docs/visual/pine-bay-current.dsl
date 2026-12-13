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
surface address 0 1873 1817 3 0 -0.5
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
render debug albedo
let frame0 = debug.frame + 90
wait until debug.frame >= frame0 timeout 180
screenshot
let frame1 = debug.frame + 31
wait until debug.frame >= frame1 timeout 180
screenshot
let frame2 = debug.frame + 31
wait until debug.frame >= frame2 timeout 180
screenshot
pause on
let frame3 = debug.frame + 31
wait until debug.frame >= frame3 timeout 180
screenshot
let frame4 = debug.frame + 31
wait until debug.frame >= frame4 timeout 180
screenshot
pause off
weather force heavy-rain 0.9 36000
let frame5 = debug.frame + 90
wait until debug.frame >= frame5 timeout 180
screenshot
let frame6 = debug.frame + 31
wait until debug.frame >= frame6 timeout 180
screenshot
render debug shadow
let frame7 = debug.frame + 31
wait until debug.frame >= frame7 timeout 180
screenshot
let frame8 = debug.frame + 31
wait until debug.frame >= frame8 timeout 180
screenshot
exit 0
