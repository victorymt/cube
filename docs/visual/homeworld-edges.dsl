# Homeworld seam, three-face corner and woodland. Compare fully published views.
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
wait frames 120
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
surface address 0 0 1032 5 0 -0.85
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 120
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
surface address 4 4095 1032 5 0 -0.85
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 120
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
surface address 4 4094 1032 5 0 -0.85
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 120
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
surface address 0 1 1032 16 0 -1.15
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 120
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
surface address 0 0 1032 16 0 -1.15
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 120
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
surface address 4 4095 1032 16 0 -1.15
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 120
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
surface address 4 4094 1032 16 0 -1.15
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 120
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
surface address 0 0 0 5 0 -0.85
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 120
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
let corner = render.coverage.main_solid_triangles
surface address 4 4095 0 5 0 -0.85
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 120
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
surface address 2 4095 4095 5 0 -0.85
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 120
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
surface address 0 0 0 5 0 -0.85
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 120
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
assert render.coverage.main_solid_triangles == corner
surface address 0 1880 1766 5 0 -0.85
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 120
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
let woodland = render.coverage.main_solid_triangles
view distance 4
surface address 0 1880 1766 5 0 -0.85
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 120
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
view distance 8
surface address 0 1880 1766 5 0 -0.85
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 120
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert stream.cube.local_terrain_ready && render.coverage.main_target_lod_missing_sections == 0
screenshot
assert render.coverage.main_solid_triangles == woodland
exit 0
