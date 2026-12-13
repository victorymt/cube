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
surface address 0 1858 1830 2 3.14 -0.83
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let site0 = debug.frame + 75
wait until debug.frame >= site0 timeout 200
assert stream.cube.local_terrain_ready
screenshot
surface address 0 1892 1819 2 3.14 -0.83
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let site1 = debug.frame + 75
wait until debug.frame >= site1 timeout 200
assert stream.cube.local_terrain_ready
screenshot
surface address 0 1880 1824 4 0 -0.5
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let site2 = debug.frame + 75
wait until debug.frame >= site2 timeout 200
assert stream.cube.local_terrain_ready
screenshot
surface address 0 1873 1817 3 0 -0.5
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let site3 = debug.frame + 75
wait until debug.frame >= site3 timeout 200
assert stream.cube.local_terrain_ready
screenshot
weather force heavy-rain 0.9 36000
surface address 0 1858 1830 2 3.14 -0.83
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let site5 = debug.frame + 75
wait until debug.frame >= site5 timeout 200
assert stream.cube.local_terrain_ready
screenshot
surface address 0 1892 1819 2 3.14 -0.83
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
let site6 = debug.frame + 75
wait until debug.frame >= site6 timeout 200
assert stream.cube.local_terrain_ready
screenshot
exit 0
