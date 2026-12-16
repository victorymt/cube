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
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 60
assert !water.feet_submerged && !water.eyes_submerged
screenshot
assert world.monument_kind == "ring"
let forest = world.monument_local
input 1 0 0 0 120
wait until player.input_frames == 0 timeout 300
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert world.monument_local.z > forest.z + 7 && !camera.inside_solid
screenshot
fly on
surface address 0 63652 233399 3 2.54 0.19
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 5400
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 130
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
surface address 0 64805 234379 860 0.7 -0.42
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 5400
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 130
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
surface address 0 67885 233879 5 -1.58 -0.52
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 5400
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 130
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
surface address 0 260645 129163 230 0.34 -0.42
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 5400
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 130
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
surface address 0 260645 129163 3700 -1.4 -0.62
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 5400
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 130
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
surface address 2 136229 76171 180 1 -0.55
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 5400
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 130
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
teleport 0 50000 0 0 -1.06
wait frames 18
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 3600
wait frames 50
assert render.coverage.far_missing == 0
screenshot
teleport 0 180000 0 0 -1.38
wait frames 18
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 3600
wait frames 50
assert render.coverage.far_missing == 0
screenshot
teleport 0 320000 0 0 -1.45
wait frames 18
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 3600
wait frames 50
assert render.coverage.far_missing == 0
screenshot
exit 0
