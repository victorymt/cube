# Pause in the entry view, inspect the same ring at different focal lengths,
# recover the actor's terrain, then photograph a ship under active thrust.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view distance 4
view first
weather damage off
weather force clear 0 36000
world time 0.4
hud debug off
fly on
surface monument ring 0 -1700 2050 -10800 0 4350 0
wait frames 30
wait until !ecology.catchup_pending && stream.surface_ready && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 5400
let actor = player.position
let entry = camera.position
let original = camera.fov
assert !camera.photo && camera.hud_visible
ui key f2
wait frames 2
assert camera.photo && !camera.hud_visible && camera.speed == 16
photo speed 64
photo move 0 200 0
photo look ${player.yaw} ${player.pitch}
photo fov 85
wait frames 20
wait until camera.surface_ready && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 5400
assert camera.speed == 64 && camera.fov == 85 && !camera.inside_solid
assert camera.position.y > entry.y + 199 && camera.position.y < entry.y + 201
assert player.position.x == actor.x && player.position.y == actor.y && player.position.z == actor.z
screenshot
wait frames 3
photo fov 35
wait frames 8
assert camera.fov == 35
screenshot
wait frames 3
photo reset
assert camera.fov == original && camera.position.y == entry.y && camera.speed == 16
photo look 0 0
photo move 0 5000 6500
photo look 3.14 -0.65
wait frames 25
wait until camera.surface_ready && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 5400
assert camera.position.z > entry.z + 6000 && !camera.inside_solid
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
wait frames 3
ui key escape
wait frames 2
wait until !camera.returning && stream.surface_ready timeout 5400
assert !camera.photo && camera.hud_visible && !game.paused
assert player.position.x == actor.x && player.position.y == actor.y && player.position.z == actor.z
assert camera.position.x == entry.x && camera.position.y == entry.y && camera.position.z == entry.z
hud visible off
teleport 344621.218750 6231.883789 183521.921875 -1.844565 -0.300668
wait frames 30
wait until stream.surface_ready && !ecology.catchup_pending timeout 5400
ship begin
wait frames 8
ship cruise 150
wait until ship.speed > 5 timeout 600
photo on
let fuel = ship.fuel
let velocity = ship.speed
let parked = player.position
photo move 0 2 -9
wait frames 25
wait until camera.surface_ready && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 5400
assert ship.driving && ship.speed == velocity && ship.fuel == fuel && !camera.inside_solid
assert player.position.x == parked.x && player.position.y == parked.y && player.position.z == parked.z
screenshot
wait frames 3
photo off
wait until !camera.returning && stream.surface_ready timeout 5400
assert !camera.photo && !camera.hud_visible && ship.driving
wait until ship.speed > velocity timeout 300
exit 0
