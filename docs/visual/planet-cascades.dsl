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
surface address 0 54272 235060 28 0 0.34
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 50
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
surface address 0 54272 234887 67 0 0.2
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 50
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
surface address 0 54272 234745 58 0 0.43
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 50
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
surface address 0 54180 234896 250 -0.45 -0.58
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 50
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
surface address 0 54272 234594 5 3.14 -0.48
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 50
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
exit 0
