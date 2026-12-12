terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
hud debug off
fly on
view first
view distance 8
weather damage off
world time 0.0
weather force snow 0.8 36000
surface address 0 1884 1762 12 0 -0.25
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1200
flora near 64
assert flora.near_nearest_taxon == "Scots Pine"
let tree = flora.near_nearest_root
let camera = tree + vec3(-16, 9, 0)
teleport ${camera.x} ${camera.y} ${camera.z} 0 0
look at ${tree.x} ${tree.y + 10} ${tree.z}
stream profile
wait until perf.report_written timeout 1800
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1200
assert stream.cube.local_terrain_ready && stream.cube.admitted > 0
assert stream.cube.observation_sequence == render.coverage.observation_sequence
assert render.coverage.admitted == stream.cube.admitted
assert render.coverage.main_solid_draws > 0
screenshot

exit 0
