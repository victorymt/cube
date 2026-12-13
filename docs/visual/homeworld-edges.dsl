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
surface address 0 1 1032 5 0 -0.85
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let ready0 = debug.frame + 120
wait until debug.frame >= ready0 timeout 360
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
surface address 0 0 1032 5 0 -0.85
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let ready1 = debug.frame + 120
wait until debug.frame >= ready1 timeout 360
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
surface address 4 4095 1032 5 0 -0.85
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let ready2 = debug.frame + 120
wait until debug.frame >= ready2 timeout 360
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
surface address 4 4094 1032 5 0 -0.85
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let ready3 = debug.frame + 120
wait until debug.frame >= ready3 timeout 360
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
surface address 0 1 1032 16 0 -1.15
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let high0 = debug.frame + 120
wait until debug.frame >= high0 timeout 360
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
surface address 0 0 1032 16 0 -1.15
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let high1 = debug.frame + 120
wait until debug.frame >= high1 timeout 360
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
surface address 4 4095 1032 16 0 -1.15
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let high2 = debug.frame + 120
wait until debug.frame >= high2 timeout 360
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
surface address 4 4094 1032 16 0 -1.15
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let high3 = debug.frame + 120
wait until debug.frame >= high3 timeout 360
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
surface address 0 0 0 5 0 -0.85
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let ready4 = debug.frame + 120
wait until debug.frame >= ready4 timeout 360
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
let corner = render.coverage.main_solid_triangles
surface address 4 4095 0 5 0 -0.85
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let ready5 = debug.frame + 120
wait until debug.frame >= ready5 timeout 360
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
surface address 2 4095 4095 5 0 -0.85
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let ready6 = debug.frame + 120
wait until debug.frame >= ready6 timeout 360
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
surface address 0 0 0 5 0 -0.85
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let ready7 = debug.frame + 120
wait until debug.frame >= ready7 timeout 360
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
assert render.coverage.main_solid_triangles == corner
surface address 0 1880 1766 5 0 -0.85
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let ready8 = debug.frame + 120
wait until debug.frame >= ready8 timeout 360
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
let woodland = render.coverage.main_solid_triangles
view distance 4
surface address 0 1880 1766 5 0 -0.85
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let ready9 = debug.frame + 120
wait until debug.frame >= ready9 timeout 360
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
view distance 8
surface address 0 1880 1766 5 0 -0.85
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let ready10 = debug.frame + 120
wait until debug.frame >= ready10 timeout 360
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
assert render.coverage.main_solid_triangles == woodland
exit 0
