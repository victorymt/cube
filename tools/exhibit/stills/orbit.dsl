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
teleport 335878.000000 304365.187500 183404.093750 -0.000000 -1.450000
wait frames 28
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0 && render.coverage.monument_missing == 0
ship begin
ship cruise 0
wait frames 40
look -0.000000 -1.450000
wait frames 50
assert ship.driving && !camera.inside_solid
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0 && render.coverage.monument_missing == 0
photo on
photo fov 90
wait frames 30
assert camera.photo && !camera.inside_solid
# a67
screenshot
photo off
wait until !camera.returning timeout 7200
teleport 335878.000000 136320.843750 183404.093750 -0.000000 -1.450000
wait frames 28
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0 && render.coverage.monument_missing == 0
look -0.000000 -1.450000
wait frames 50
assert ship.driving && !camera.inside_solid
photo on
photo fov 102
wait frames 30
assert camera.photo && !camera.inside_solid
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0 && render.coverage.monument_missing == 0
# a71
screenshot
photo off
wait until !camera.returning timeout 7200
exit 0
