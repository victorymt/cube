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
wait frames 30
wait until stream.surface_ready && render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 60
assert !camera.inside_solid && player.velocity.y == 0
assert !water.feet_submerged && !water.eyes_submerged
assert world.monument_kind == "ring" && world.monument_local.z < -17000
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert render.coverage.monument_parts > 0 && render.coverage.monument_missing == 0
let startPoint = world.monument_local
screenshot
input 1 0 0 0 120
wait until player.input_frames == 0 || camera.inside_solid timeout 320
assert !camera.inside_solid
assert world.monument_local.z > startPoint.z + 7
let ground = player.position.y
screenshot
fly on
input 0 0 1 1 190
wait until player.input_frames == 0 || camera.inside_solid timeout 230
assert player.position.y > ground + 16 && !camera.inside_solid
screenshot
exit 0
