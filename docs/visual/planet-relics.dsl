terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 3
weather damage off
hud debug off
weather force clear 0 36000
world time 0.44
fly on
surface monument machine 0 -4750 1280 -6320 0 380 0
wait frames 14
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
surface monument machine 1 2654 1404 -5140 0 310 0
wait frames 14
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
surface monument machine 0 0 85 -1790 0 143 -140
wait frames 14
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
surface monument machine 0 0 4 -1170 0 3 -500
wait frames 14
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
surface monument wreck 0 2170 2150 -5730 0 230 50
wait frames 14
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
surface monument wreck 0 -7320 1533 3751 -410 520 0
wait frames 14
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
surface monument wreck 0 0 6 -1040 0 50 310
wait frames 14
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
surface monument citadel 0 4630 1574 -5080 10 250 0
wait frames 14
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
surface monument citadel 0 -1940 -1050 -2580 120 -40 0
wait frames 14
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
surface monument citadel 0 0 10 -911 0 6 0
wait frames 14
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
surface monument citadel 0 1090 4 0 0 560 0
wait frames 14
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
exit 0
