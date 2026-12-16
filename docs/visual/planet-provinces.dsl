terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 5
weather damage off
hud debug off
weather force clear 0 36000
world time 0.44
fly on
surface address 0 75292 130012 86 2.03 0.13
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 54
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
surface address 0 75292 130012 170 -1.25 0.22
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 54
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
surface address 0 75292 130012 3350 -0.96 -0.68
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 54
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
surface address 4 103718 71579 85 1.57 0.3
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 54
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
surface address 1 36562 165747 2200 -2.39 -0.71
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 54
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
surface address 5 127024 38429 5500 -1.4 -1.1
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 54
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
surface address 5 131056 35321 560 1.6 0.25
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 54
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
surface address 0 17514 251000 96 -2.5 0.23
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 54
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
surface address 1 190120 164621 140 2.7 -0.4
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 54
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
exit 0
