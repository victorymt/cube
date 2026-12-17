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
teleport 335878.000000 8908.154297 183404.093750 2.063537 -0.769517
wait frames 28
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0 && render.coverage.monument_missing == 0
ship begin
ship cruise 0
wait frames 40
view third
look 2.063537 -0.769517
wait frames 50
assert ship.driving && !camera.inside_solid
wait frames 30
assert !camera.photo && !camera.inside_solid
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0 && render.coverage.monument_missing == 0
# a60
screenshot
teleport 335878.000000 11911.935547 183404.093750 2.063537 -1.073557
wait frames 28
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0 && render.coverage.monument_missing == 0
look 2.063537 -1.073557
wait frames 50
assert ship.driving && !camera.inside_solid
wait frames 30
assert !camera.photo && !camera.inside_solid
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0 && render.coverage.monument_missing == 0
# a61
screenshot
teleport 335878.000000 31455.968750 183404.093750 2.063537 -1.438621
wait frames 28
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0 && render.coverage.monument_missing == 0
look 2.063537 -1.438621
wait frames 50
assert ship.driving && !camera.inside_solid
wait frames 30
assert !camera.photo && !camera.inside_solid
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0 && render.coverage.monument_missing == 0
# a63
screenshot
exit 0
