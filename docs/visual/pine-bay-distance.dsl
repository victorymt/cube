# Pine Bay. Ridge, high inland and coastal views, rain and a cube edge.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
hud debug off
view first
view distance 12
weather damage off
weather force clear 0 36000
world time 0.5
fly on
surface address 0 1871 1807 27 0.09 -0.16
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 160
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 1800
screenshot
surface address 0 1871 1807 142 0.09 -0.38
wait frames 160
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 1800
screenshot
surface address 0 1871 1807 142 2.85 -0.38
wait frames 30
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 1800
screenshot
surface address 0 1871 1807 2 2.85 -0.2
wait frames 120
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 1800
screenshot
weather force heavy-rain 0.9 36000
wait frames 160
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 1800
screenshot
weather force clear 0 36000
surface address 0 1 1032 72 0 -0.22
wait until stream.surface_ready && stream.cube.available timeout 1800
wait until render.coverage.main_drawn_sections > 0 && render.coverage.main_target_lod_missing_sections == 0 timeout 1800
wait frames 160
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 1800
screenshot
# The horizon must survive the smallest local budget and lateral movement.
view distance 1
surface address 0 1871 1807 142 2.85 -0.38
wait until stream.surface_ready && stream.cube.available timeout 1800
wait frames 160
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 1800
screenshot
input 0 1 0 1 240
wait until player.input_frames == 0 timeout 600
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 1800
screenshot
exit 0
