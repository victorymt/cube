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
surface monument ring 0 0 2850 -21400 0 4950 0
wait frames 14
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
surface monument ring 0 -1700 2050 -10800 0 4350 0
wait frames 14
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
surface monument ring 0 7800 3760 -8500 0 4500 0
wait frames 14
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
surface monument ring 0 -3540 780 -2830 -3050 1440 0
wait frames 14
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
surface monument ring 0 -3120 47 -1460 -3120 20 -450
wait frames 14
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
surface monument ring 0 -3120 4 -998 -3120 7 -447
wait frames 14
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
assert render.coverage.monument_walk > 0
fly off
wait frames 90
assert player.velocity.y == 0 && !camera.inside_solid
screenshot
repeat 3 {
  input 1 0 0 1 600
  wait until player.input_frames == 0 || camera.inside_solid timeout 660
  assert !camera.inside_solid
  assert world.monument_local.y > -0.05 && world.monument_local.y < 0.05
  screenshot
}
assert world.monument_local.z > -768 && world.monument_local.z < -739
let lane = world.monument_local.x
input 0 1 0 1 600
wait until player.input_frames == 0 || camera.inside_solid timeout 660
assert !camera.inside_solid
assert world.monument_local.x < lane - 25 && world.monument_local.x > lane - 48
assert world.monument_local.y > -0.05 && world.monument_local.y < 0.05
screenshot
input 0 -1 0 1 190
wait until player.input_frames == 0 || camera.inside_solid timeout 250
assert !camera.inside_solid && world.monument_local.x > lane - 21
screenshot
fly on
surface monument viaduct 0 9300 2104 -10480 0 -500 0
wait frames 14
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
surface monument viaduct 0 665 -1020 -2700 600 -710 0
wait frames 14
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
surface monument foundry 0 220 -660 -5240 0 -200 0
wait frames 14
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
exit 0
