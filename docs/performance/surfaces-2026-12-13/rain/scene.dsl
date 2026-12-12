terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
hud debug off
fly on
view first
view distance 8
weather damage off
world time 0.5
weather force heavy-rain 0.9 36000
surface address 0 2092 1700 12 0 -0.35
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
