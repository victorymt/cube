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
surface monument spire 0 -9430 920 -19330 0 11740 0
wait frames 14
wait until stream.surface_ready timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
surface monument spire 0 2180 321 -3870 0 2980 0
wait frames 14
wait until stream.surface_ready timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
surface monument spire 0 4210 32380 -13420 0 41890 0
wait frames 14
wait until stream.surface_ready timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
surface monument spire 0 5030 49500 -7440 0 43870 0
wait frames 14
wait until stream.surface_ready timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
surface monument spire 0 0 45094 -1410 0 45103 0
wait frames 14
wait until stream.surface_ready timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
fly off
wait frames 120
assert player.velocity.y == 0
assert player.position.y > 46080 && player.position.y < 46087
input 1 0 0 1 440
wait until player.input_frames == 0 || camera.inside_solid timeout 500
assert !camera.inside_solid
assert world.monument_local.z > -1360
assert world.monument_local.y > 45089.9 && world.monument_local.y < 45090.1
screenshot
fly on
surface monument spire 0 0 45094 0 8160 45160 0
wait frames 14
wait until stream.surface_ready timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
surface monument spire 0 5207 45094 0 7310 45093 0
wait frames 14
wait until stream.surface_ready timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
fly off
wait frames 120
assert player.velocity.y == 0 && !camera.inside_solid
input 1 0 0 1 420
wait until player.input_frames == 0 || camera.inside_solid timeout 500
assert !camera.inside_solid
assert world.monument_local.x > 5250
screenshot
fly on
surface monument spire 0 35680 85300 -129430 0 -34600 0
wait frames 14
wait until stream.surface_ready timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
surface monument spire 0 10000 -167000 -542000 0 -167000 0
wait frames 14
wait until stream.surface_ready timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 42
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
assert !camera.inside_solid
screenshot
exit 0
