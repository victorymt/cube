# Exercise the live on-foot camera in a fresh, flat Homeworld.
terrain flat
start
wait until game.screen == "playing" timeout 7200
wait until stream.surface_ready && !ecology.catchup_pending timeout 1800
weather force clear 0 36000
weather damage off
world time 0.5
view first
fly off
teleport 0 18 0 0 0
wait until stream.surface_ready && !ecology.catchup_pending timeout 1800
wait until player.velocity.y == 0 timeout 300
wait frames 60
let rest = camera.fov
input 1 0 0 0 42
wait until player.velocity.z > 4 && camera.fov > rest + 0.5 timeout 42
assert camera.position.y > player.position.y + 1.549 && camera.position.y < player.position.y + 1.551
input 1 0 0 1 45
wait until player.velocity.z > 7 && camera.fov > rest + 3 timeout 45
assert !camera.inside_solid && camera.position.y > player.position.y + 1.549 && camera.position.y < player.position.y + 1.551
screenshot
input 0 0 0 0 60
wait until player.input_frames == 0 timeout 90
assert camera.fov < rest + 0.1
input 0 0 1 0 2
wait until player.velocity.y < -3 timeout 90
wait until player.velocity.y == 0 timeout 60
wait until camera.fov < rest - 0.2 timeout 12
assert camera.position.y > player.position.y + 1.549 && camera.position.y < player.position.y + 1.551
wait frames 45
assert camera.fov > rest - 0.1 && camera.fov < rest + 0.1
view third
look 0 0
wait frames 3
assert camera.position.z < player.position.z - 3.4
# Looking up puts the follow camera into the ground if it misses occlusion.
look 0 1.25
wait frames 2
assert camera.position.y > player.position.y && camera.position.y < player.position.y + 0.6
assert !camera.inside_solid
look 0 0
wait frames 1
assert camera.position.z > player.position.z - 3.4
wait until camera.position.z < player.position.z - 3.45 timeout 50
assert !camera.inside_solid
look 0 -0.8
wait frames 2
assert target.hit
screenshot
exit 0
