# Follow the expedition departure using the ordinary on-foot controller.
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
let home = player.position
screenshot
input 1 0 0 0 120
wait frames 1
assert player.velocity.z > 0 && player.velocity.z < 3
screenshot
wait frames 16
assert player.velocity.z > 3.5 && player.velocity.z < 3.9
screenshot
wait until player.input_frames == 0 || camera.inside_solid timeout 320
assert !camera.inside_solid && player.velocity.z > 0
let release = player.position
wait until player.velocity.x == 0 && player.velocity.z == 0 timeout 20
let stop = player.position
assert stop.z > release.z + 0.03 && stop.z < release.z + 0.3
assert stop.z > home.z + 7.4 && stop.z < home.z + 7.55
assert stop.x > home.x + 12.1 && stop.x < home.x + 12.35
assert stop.y > home.y - 0.02 && stop.y < home.y + 0.02
screenshot
# Half-stick movement should stay slow even once accelerated.
input -0.5 0 0 0 120
wait frames 16
assert player.velocity.z < -1.7 && player.velocity.z > -2
screenshot
wait until player.input_frames == 0 || camera.inside_solid timeout 320
wait until player.velocity.x == 0 && player.velocity.z == 0 timeout 20
assert !camera.inside_solid && player.velocity.y == 0
assert player.position.z > home.z + 3.65 && player.position.z < home.z + 3.85
assert player.position.x > home.x + 6 && player.position.x < home.x + 6.25
screenshot
input -1 0 0 0 60
wait until player.input_frames == 0 || camera.inside_solid timeout 160
wait until player.velocity.x == 0 && player.velocity.z == 0 timeout 20
assert !camera.inside_solid && player.velocity.y == 0
assert player.position.z > home.z - 0.1 && player.position.z < home.z + 0.1
assert player.position.x > home.x - 0.1 && player.position.x < home.x + 0.1
assert player.position.y > home.y - 0.02 && player.position.y < home.y + 0.02
screenshot
exit 0
