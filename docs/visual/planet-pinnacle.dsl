# Repeat the outbound, reverse and near-foot views from the expedition.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 4
weather damage off
hud debug off
weather force clear 0 36000
weather cloud cumulus 0.55 36000
world time 0.4
fly on
teleport 311716.875000 1075.100098 167239.078125 0.732166 0.480000
wait frames 48
wait until stream.surface_ready && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 4800
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
teleport 316712.718750 3139.068604 170117.750000 0.757530 .20
wait frames 48
wait until stream.surface_ready && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 4800
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
teleport 323716.531250 5891.026367 173793.640625 0.793521 -.04
wait frames 48
wait until stream.surface_ready && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 4800
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
teleport 331620.687500 7207.979492 177491.812500 0.834666 -.23
wait frames 48
wait until stream.surface_ready && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 4800
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
teleport 336060.031250 7089.019043 179380.984375 0.857991 -0.040000
wait frames 48
wait until stream.surface_ready && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 4800
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
teleport 348283.375000 6785.116211 183970.031250 -2.218602 0.004278
wait frames 48
wait until stream.surface_ready && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 4800
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
teleport 344621.218750 6231.883789 183521.921875 -1.844565 -0.300668
wait frames 48
wait until stream.surface_ready && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 4800
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
teleport 335883.156250 1378.199463 183402.718750 -2.284707 .4
wait frames 48
wait until stream.surface_ready && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 4800
assert !camera.inside_solid && render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
exit 0
