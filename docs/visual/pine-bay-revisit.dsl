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
wait until stream.surface_ready && stream.cube.local_terrain_ready timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
# Visible sections can be complete while the rest of the window is still loading.
wait frames 120
wait until render.coverage.target_missing_sections == 0 && render.coverage.live_pending == 0 && render.coverage.far_pending == 0 timeout 5400
assert render.coverage.target_missing_sections == 0
let initial_target_exact = render.coverage.target_exact
let initial_target_half = render.coverage.target_half
let initial_target_quarter = render.coverage.target_quarter
let initial_main_drawn_sections = render.coverage.main_drawn_sections
let initial_main_solid_triangles = render.coverage.main_solid_triangles
let initial_main_water_triangles = render.coverage.main_water_triangles
let initial_main_flora_triangles = render.coverage.main_flora_triangles
screenshot
surface address 0 1940 1807 2 2.85 -0.35
wait until stream.surface_ready && stream.cube.local_terrain_ready timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 120
wait until render.coverage.target_missing_sections == 0 && render.coverage.live_pending == 0 && render.coverage.far_pending == 0 timeout 5400
surface address 0 1871 1807 2 2.85 -0.35
wait until stream.surface_ready && stream.cube.local_terrain_ready timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 120
wait until render.coverage.target_missing_sections == 0 && render.coverage.live_pending == 0 && render.coverage.far_pending == 0 timeout 5400
assert render.coverage.target_missing_sections == 0
assert render.coverage.target_exact == initial_target_exact
assert render.coverage.target_half == initial_target_half
assert render.coverage.target_quarter == initial_target_quarter
assert render.coverage.main_drawn_sections == initial_main_drawn_sections
assert render.coverage.main_solid_triangles == initial_main_solid_triangles
assert render.coverage.main_water_triangles == initial_main_water_triangles
assert render.coverage.main_flora_triangles == initial_main_flora_triangles
screenshot
exit 0
