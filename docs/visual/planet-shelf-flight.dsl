# Isolated test. Start under a natural shelf. Fly out, climb beyond its
# edge, reverse above it and land on the rock over the starting address.
# The landing surface at 3514 m is about 2.56 km above the ground.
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
hud visible off
surface address 0 253291 224888 1248 0 1.01
wait frames 20
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 10500
wait frames 10
let base = player.position
cell inspect address 0 253291 224888 2200
assert cell.known && cell.block == "Air"
cell inspect address 0 253291 224888 3513
assert cell.known && cell.block == "Stone"
cell inspect address 0 253291 224888 3514
assert cell.known && cell.block == "Air"
screenshot
ship begin
view third
look 0 0
wait frames 16
screenshot
ship cruise 160
repeat 6 {
    wait frames 120
    assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
    assert render.coverage.live_missing == 0 && render.coverage.far_missing == 0
    screenshot
}
wait until ship.travelled + ship.braking_distance >= 2300 || ship.contacts > 0 || ship.waits > 0 timeout 3600
ship brake
wait until !ship.braking && ship.speed == 0 timeout 900
screenshot
assert player.position.z > base.z + 2150 && player.position.y == base.y
look 3.14159265 .40
wait frames 24
screenshot
assert ship.contacts == 0 && ship.waits == 0
ship cruise 0
ship input 0 0 1 600
wait until player.position.y + ship.braking_distance > 3900 || ship.contacts > 0 timeout 1200
ship brake
wait until !ship.braking && ship.speed == 0 timeout 1800
screenshot
assert player.position.y > 3800 && ship.contacts == 0 && ship.waits == 0
# The return leg follows the same meridian at a larger radius.
look 3.14159265 0
ship cruise 160
repeat 6 {
    wait frames 120
    assert ship.contacts == 0 && ship.waits == 0 && !camera.inside_solid
    assert render.coverage.live_missing == 0 && render.coverage.far_missing == 0
    screenshot
}
wait until player.position.z - base.z < ship.braking_distance + 24 || ship.contacts > 0 timeout 3600
ship brake
wait until !ship.braking && ship.speed == 0 timeout 900
assert player.position.z > base.z && ship.contacts == 0 && ship.waits == 0
screenshot
# Finish alignment at docking speed so the descent stays over the pad.
ship cruise 9
wait until player.position.z - base.z <= ship.braking_distance + 0.10 timeout 720
ship brake
wait until !ship.braking && ship.speed == 0 timeout 480
look 1.48 -1.15
wait frames 18
screenshot
assert player.position.x > base.x - 0.5 && player.position.x < base.x + 0.5
assert player.position.z > base.z - 0.5 && player.position.z < base.z + 0.5
ship cruise 0
ship input 0 0 -1 550
wait until player.position.y - ship.braking_distance < 3545 || ship.contacts > 0 timeout 1600
ship brake
wait until !ship.braking && ship.speed == 0 timeout 900
assert ship.contacts == 0 && ship.waits == 0 && player.position.y > 3520
look 1.48 0
wait until stream.surface_ready && render.coverage.live_local > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
screenshot
ship input 0 0 -1 120
wait until ship.contacts == 1 timeout 900
ship brake
wait until !ship.braking && ship.speed == 0 timeout 420
assert player.position.y > 3513.99 && player.position.y < 3514.02
assert ship.travelled > 6640 && ship.travelled < 6850
assert ship.contacts == 1 && ship.waits == 0 && !camera.inside_solid
screenshot
view first
ship exit
wait frames 16
assert !ship.driving && ship.docked && !camera.inside_solid
assert render.coverage.live_local > 0 && ship.waits == 0
screenshot
exit 0
