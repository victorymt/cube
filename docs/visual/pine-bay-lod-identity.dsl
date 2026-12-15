# Pine Bay. Fixed camera, changing local distance. Compare effective distances in reports.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
hud debug off
view first
weather damage off
weather force clear 0 36000
world time 0.5
fly on
view distance 12
surface address 0 1871 1807 85 0.09 -0.45
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 2400
wait frames 210
screenshot
view distance 6
surface address 0 1871 1807 85 0.09 -0.45
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 2400
wait frames 210
screenshot
view distance 3
surface address 0 1871 1807 85 0.09 -0.45
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 2400
wait frames 210
screenshot
view distance 12
surface address 0 1871 1807 85 0.09 -0.45
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 2400
wait frames 210
screenshot
exit 0
