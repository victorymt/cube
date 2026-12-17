# Compare the live horizon at identical cameras with and without surface colour.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 4
weather damage off
hud debug off
weather force clear 0 36000
world time 0.4
hud visible off
wait frames 60
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0
world time 0.4
wait frames 20
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && render.coverage.far_patches > 0 && render.coverage.far_missing == 0
screenshot
render debug final
fly on
surface address 0 67885 233879 5 -1.58 -0.52
wait frames 60
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0
world time 0.4
wait frames 20
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && render.coverage.far_patches > 0 && render.coverage.far_missing == 0
screenshot
render debug final
teleport 311716.875000 1075.100098 167239.078125 0.732166 0.480000
wait frames 60
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0
world time 0.4
wait frames 20
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && render.coverage.far_patches > 0 && render.coverage.far_missing == 0
screenshot
render debug final
teleport 323716.531250 5891.026367 173793.640625 0.793521 -.04
wait frames 60
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0
world time 0.4
wait frames 20
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && render.coverage.far_patches > 0 && render.coverage.far_missing == 0
screenshot
render debug final
teleport 331620.687500 7207.979492 177491.812500 0.834666 -.23
wait frames 60
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0
world time 0.4
wait frames 20
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && render.coverage.far_patches > 0 && render.coverage.far_missing == 0
screenshot
render debug final
teleport 344621.218750 6231.883789 183521.921875 -1.844565 -0.300668
wait frames 60
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0
world time 0.4
wait frames 20
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && render.coverage.far_patches > 0 && render.coverage.far_missing == 0
screenshot
render debug final
teleport 335883.156250 1378.199463 183402.718750 -2.284707 .4
wait frames 60
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0
world time 0.4
wait frames 20
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && render.coverage.far_patches > 0 && render.coverage.far_missing == 0
screenshot
render debug final
surface monument ring 0 -3120 9 -741 -3120 10 -1020
wait frames 60
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0
world time 0.4
wait frames 20
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && render.coverage.far_patches > 0 && render.coverage.far_missing == 0
screenshot
render debug final
teleport 336623.0625 50000 183695.8125 0 -1.06
wait frames 60
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0
world time 0.4
wait frames 20
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && render.coverage.far_patches > 0 && render.coverage.far_missing == 0
screenshot
render debug final
teleport 336623.0625 320000 183695.8125 0 -1.45
wait frames 60
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 5400
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0
world time 0.4
wait frames 20
screenshot
render debug clay
wait frames 8
assert render.debug_mode == "clay" && render.coverage.far_patches > 0 && render.coverage.far_missing == 0
screenshot
render debug final
hud visible on
wait frames 4
assert render.debug_mode == "final"
screenshot
exit 0
