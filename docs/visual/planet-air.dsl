terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 3
weather damage off
hud debug off
weather force clear 0 36000
world time 0.24
fly on
surface monument ring 0 0 2850 -21400 0 4950 0
wait frames 14
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
world time 0.29
wait frames 90
screenshot
world time 0.50
wait frames 90
screenshot
world time 0.71
wait frames 90
screenshot
world time 0.76
wait frames 90
screenshot
world time 0.01
wait frames 90
screenshot
world time 0.30
surface monument ring 0 1980 2950 -6150 0 5190 0
wait frames 14
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
surface monument ring 0 -2950 2040 -1730 -2330 5850 0
wait frames 14
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
world time 0.16
fly on
teleport 0 180000 0 0 -1.38
wait frames 30
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0
screenshot
world time 0.25
wait frames 60
screenshot
world time 0.33
wait frames 60
screenshot
world time 0.50
wait frames 60
screenshot
world time 0.70
wait frames 60
screenshot
world time 0.77
wait frames 60
screenshot
world time 0.84
wait frames 60
screenshot
world time 0.01
wait frames 60
screenshot
exit 0
