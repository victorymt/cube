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
surface address 0 1880 1766 2 3.14 -0.08
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let settle = debug.frame + 90
wait until debug.frame >= settle timeout 180
screenshot
surface address 0 1884 1808 2 2.08 -0.27
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let edge = debug.frame + 90
wait until debug.frame >= edge timeout 180
screenshot
# Offshore overview. Use a fixed offset above the seabed for the return view.
surface address 0 1884 1838 30 0.35 0.12
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let bay = debug.frame + 90
wait until debug.frame >= bay timeout 180
screenshot
exit 0
