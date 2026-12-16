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
surface address 0 255089 227869 282 -0.842 0
wait frames 24
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
wait frames 32
ship begin
view third
wait frames 15
screenshot
let sx = player.position.x
let sz = player.position.z
ship cruise 150
repeat 5 {
    wait frames 120
    assert !camera.inside_solid && !ship.contact
    screenshot
}
assert ship.speed > 149 && ship.speed < 151 && ship.travelled > 1250
let braking = ship.braking_distance
let start = ship.travelled
ship brake
wait until !ship.braking timeout 480
assert ship.speed == 0 && ship.travelled > start + braking - 4
assert ship.travelled < start + braking + 10 && ship.travelled < 1600
screenshot
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 timeout 7200
screenshot
look 2.303 0
wait frames 40
screenshot
ship cruise 150
repeat 5 {
    wait frames 120
    assert !camera.inside_solid && !ship.contact
    screenshot
}
ship brake
wait until !ship.braking timeout 480
assert ship.contacts == 0 && ship.waits == 0 && ship.speed == 0
assert ship.travelled > 3000 && ship.travelled < 3200
assert player.position.x > sx - 15 && player.position.x < sx + 15
assert player.position.z > sz - 15 && player.position.z < sz + 15
screenshot
wait until render.coverage.live_pending == 0 && render.coverage.far_pending == 0 timeout 7200
screenshot
exit 0
