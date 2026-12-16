terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 3
weather damage off
hud debug off
weather force clear 0 36000
world time 0.47
fly on
surface monument spire 0 2180 321 -3870 0 2980 0
wait frames 160
assert render.coverage.far_draws > 0 && render.coverage.far_missing == 0
assert render.coverage.monument_parts > 0 && !camera.inside_solid
screenshot
wait frames 160
assert render.coverage.far_draws > 0 && render.coverage.far_missing == 0
screenshot
wait until stream.surface_ready && render.coverage.live_pending == 0 && render.coverage.far_pending == 0 timeout 7200
screenshot
look -1.89125 -0.15
wait frames 4
assert render.coverage.far_draws > 0 && render.coverage.far_missing == 0
screenshot
input 1 0 1 1 600
wait until player.input_frames == 0 || camera.inside_solid || render.coverage.far_draws == 0 || render.coverage.far_missing > 0 timeout 660
assert player.input_frames == 0 && !camera.inside_solid && render.coverage.far_draws > 0 && render.coverage.far_missing == 0
screenshot
wait until stream.surface_ready && render.coverage.live_pending == 0 && render.coverage.far_pending == 0 timeout 7200
assert render.coverage.live_missing == 0 && render.coverage.far_missing == 0
screenshot
exit 0
