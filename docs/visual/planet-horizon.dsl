terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 5
weather damage off
hud debug off
weather force clear 0 36000
world time 0.5
fly on
surface address 0 130980 130864 29 1 -0.18
wait frames 8
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 132
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
surface address 0 130980 130864 780 1 -0.25
wait frames 8
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 132
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
surface address 0 130980 130864 5600 1 -0.45
wait frames 8
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 132
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
surface address 0 130980 130864 13600 1 -0.65
wait frames 8
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 132
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
teleport 0 50000 0 0 -1.06
wait frames 18
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 3600
assert render.coverage.live_requested == 0
wait frames 132
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
teleport 0 180000 0 0 -1.38
wait frames 18
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 3600
assert render.coverage.live_requested == 0
wait frames 132
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
teleport 0 320000 0 0 -1.45
wait frames 18
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 3600
assert render.coverage.live_requested == 0
wait frames 132
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
exit 0
