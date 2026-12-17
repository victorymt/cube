terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 4
weather damage off
hud debug off
hud visible off
weather force clear 0 36000
weather cloud cumulus 0.55 36000
world time 0.4
fly on
teleport 318513.125000 1630.403809 176463.343750 0.418896 1.270000
wait frames 28
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0 && render.coverage.monument_missing == 0
ship begin
ship cruise 0
wait frames 40
look 0.418896 1.270000
wait frames 50
assert ship.driving && !camera.inside_solid
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0 && render.coverage.monument_missing == 0
photo on
photo fov 90
wait frames 30
assert camera.photo && !camera.inside_solid
# a13
screenshot
photo off
wait until !camera.returning timeout 7200
teleport 318513.125000 1630.403809 176463.343750 1.390311 0.000000
wait frames 28
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0 && render.coverage.monument_missing == 0
look 1.390311 0.000000
wait frames 50
assert ship.driving && !camera.inside_solid
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0 && render.coverage.monument_missing == 0
photo on
photo fov 90
wait frames 30
assert camera.photo && !camera.inside_solid
# a15
screenshot
photo off
wait until !camera.returning timeout 7200
teleport 348276.843750 6789.630859 183970.031250 -2.219140 -0.034668
wait frames 28
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0 && render.coverage.monument_missing == 0
look -2.219140 -0.034668
wait frames 50
assert ship.driving && !camera.inside_solid
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0 && render.coverage.monument_missing == 0
photo on
photo fov 90
wait frames 30
assert camera.photo && !camera.inside_solid
# a32
screenshot
photo off
wait until !camera.returning timeout 7200
teleport 346752.593750 6541.105957 183788.062500 -1.833117 -0.323602
wait frames 28
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0 && render.coverage.monument_missing == 0
look -1.833117 -0.323602
wait frames 50
assert ship.driving && !camera.inside_solid
photo on
photo fov 102
wait frames 30
assert camera.photo && !camera.inside_solid
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0 && render.coverage.monument_missing == 0
# a34
screenshot
photo off
wait until !camera.returning timeout 7200
exit 0
