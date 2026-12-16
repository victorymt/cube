terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 3
weather damage off
hud debug off
weather force clear 0 36000
world time 0.48
fly on
surface address 0 252449 228829 405 -0.848 0.13
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 52
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert !camera.inside_solid
screenshot
surface address 0 254417 228109 364 -0.845 0.19
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 52
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert !camera.inside_solid
screenshot
surface address 0 255953 227549 -811 2.3 0.02
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 52
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert !camera.inside_solid
screenshot
surface address 0 257201 227101 76 2.299 0.1
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 52
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert !camera.inside_solid
screenshot
surface address 1 187336 157094 -827 1.1 0.04
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 52
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert !camera.inside_solid
screenshot
surface address 0 255089 227869 282 -0.842 0.01
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 52
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert !camera.inside_solid
screenshot
let startX = player.position.x
let startZ = player.position.z
repeat 2 {
  input 1 0 0 1 600
  wait until player.input_frames == 0 || camera.inside_solid timeout 660
  assert !camera.inside_solid
  screenshot
}
assert player.position.x < startX - 95
assert player.position.z > startZ + 85
look 2.30 0.05
wait frames 4
screenshot
repeat 2 {
  input 1 0 0 1 600
  wait until player.input_frames == 0 || camera.inside_solid timeout 660
  assert !camera.inside_solid
  screenshot
}
assert player.position.x > startX - 1 && player.position.x < startX + 1
assert player.position.z > startZ - 1 && player.position.z < startZ + 1
surface address 0 255953 227549 -502 2.3 0.03
wait frames 12
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 52
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert !camera.inside_solid
screenshot
input 0 0 1 0 150
wait until player.input_frames == 0 || camera.inside_solid timeout 180
assert !camera.inside_solid
assert player.position.y > 871 && player.position.y < 871.3
screenshot
exit 0
