# Independent boundary diagnostic above the pier reached in planet-expedition.
# Only the initial placement uses debug motion.
terrain varied
world seed 1448040515
start
wait until game.screen == "playing" timeout 7200
view first
view distance 3
weather damage off
hud debug off
weather force clear 0 36000
world time 0.4
fly on
teleport 336623.0625 394000 183695.8125 0 -1.45
wait frames 60
wait until stream.surface_ready && render.coverage.far_pending == 0 timeout 4200
ship begin
view first
look 0 -1.45
let base = player.position
let bearing = player.yaw
wait frames 10
screenshot
ship cruise 0
ship input 0 0 1 600
wait until player.position.y > 398000 || world.dimension == "space" timeout 700
assert world.dimension == "home" && render.coverage.far_faces == 63
assert render.coverage.far_patches > 0 && render.coverage.far_missing == 0
screenshot
wait until world.dimension == "space" timeout 420
assert ship.driving && ship.input_frames == 0
screenshot
status
ui key e
wait frames 8
screenshot
# Sample the last part of the unskipped alignment in the space reference frame.
wait frames 167
assert world.dimension == "space" && render.coverage.far_faces == 63
assert render.coverage.far_draws > 0 && render.coverage.far_pending == 0
screenshot
wait until world.dimension == "home" timeout 480
assert ship.driving && ship.speed == 0 && ship.input_frames == 0
assert player.position.y == 396000 && player.position.x == base.x && player.position.z == base.z
assert player.yaw > bearing - 0.0001 && player.yaw < bearing + 0.0001
screenshot
wait frames 600
assert ship.driving && ship.speed == 0 && player.position.y == 396000
assert render.coverage.far_faces == 63 && render.coverage.far_missing == 0
assert render.coverage.far_patches > 0 && stream.cube.admitted == 0
screenshot
# Cross a second time. The key to finish the approach must not exit the ship.
ship cruise 0
ship input 0 0 1 600
wait until world.dimension == "space" timeout 700
ui key e
wait frames 8
assert world.dimension == "space" && ship.driving
ui key e
wait until world.dimension == "home" timeout 12
assert ship.driving && ship.speed == 0 && player.position.y == 396000
assert player.yaw > bearing - 0.0001 && player.yaw < bearing + 0.0001
wait until render.coverage.far_pending == 0 && render.coverage.far_faces == 63 timeout 2400
screenshot
ship cruise 0
repeat 6 {
    repeat 2 {
        ship input 0 0 -1 600
        wait until ship.input_frames == 0 timeout 680
        assert ship.driving && ship.waits == 0 && ship.contacts == 0 && !camera.inside_solid
    }
    screenshot
}
repeat 13 {
    ship input 0 0 -1 600
    wait until ship.input_frames == 0 || player.position.y < 4500 timeout 680
}
ship brake
wait until !ship.braking timeout 900
assert ship.speed == 0 && player.position.y < 4500 && player.position.y > 3000
assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
view third
look monument ring 0 0 4400 0
wait until stream.surface_ready && stream.cube.ready > 0 timeout 3600
wait until render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 3600
assert world.monument_key == 1565584381 && world.monument_kind == "ring"
assert player.position.x == base.x && player.position.z == base.z
assert ship.fuel > 50 && ship.travelled > 400000 && render.coverage.monument_parts > 0
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
screenshot
exit 0
