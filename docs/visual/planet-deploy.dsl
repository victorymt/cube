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
ui key 0
look -2.93996 -0.34
wait frames 12
render pick 640 360
screenshot
mouse right
wait frames 15
screenshot
assert ship.docked && target.block == "Spaceship"
mouse right
wait frames 12
assert ship.driving && !ship.docked
look 0.725232 0.12
view third
ship cruise 0
ship input 0 0 1 160
wait frames 90
screenshot
wait frames 72
ship brake
wait until ship.speed == 0 timeout 500
assert ship.contacts == 0 && ship.waits == 0 && player.position.y > 360
screenshot
exit 0
