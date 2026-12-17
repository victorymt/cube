# Descend the collapse, walk the limestone bench and return to daylight.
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
surface address 0 252439 224599 568 -1.17 -1.35
wait frames 20
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 7200
assert !camera.inside_solid && !water.eyes_submerged && player.position.y > 350
# h1
screenshot
ship begin
ship cruise 0
ship input 0 0 -1 600
wait until player.position.y < 110 timeout 800
assert !camera.inside_solid && ship.contacts == 0 && ship.waits == 0
# h2
screenshot
wait until player.position.y < -96 timeout 800
assert !camera.inside_solid && ship.contacts == 0 && ship.waits == 0
look -1.17 -.39
wait frames 5
# h3
screenshot
wait until player.position.y < -192.5 || ship.contact timeout 700
ship brake
wait until ship.speed == 0 timeout 600
wait frames 20
assert player.position.y > -193.1 && player.position.y < -192.8
assert ship.waits == 0 && ship.contacts == 1 && !camera.inside_solid
let touchdown = player.position
assert !camera.inside_solid
ship exit
wait frames 14
# h5
screenshot
assert !ship.driving && ship.docked && !camera.inside_solid
assert !water.feet_submerged && !water.eyes_submerged
# Approach along the dry shelf. Stop above the waterline.
look -1.17 -0.11
input 1 0 0 1 450
wait until ship.dock_distance > 24 timeout 500
input 0 0 0 0 1
wait frames 35
assert !camera.inside_solid && !water.feet_submerged && player.velocity.y == 0
assert player.position.y > -193.1 && player.position.y < -192.8
assert stream.surface_ready && render.coverage.live_missing == 0
cell inspect address 0 252525 224595 -198
assert cell.known && cell.water_volume == 255
cell inspect address 0 252525 224595 -197
assert cell.known && cell.water_volume == 0 && cell.block == "Air"
assert !camera.inside_solid
look -.68 .09
wait frames 12
assert !camera.inside_solid
look -1.84 .13
wait frames 12
# h8
screenshot
# Follow the parked ship's location back. Keep the player on the dry shelf.
look at ${touchdown.x} ${touchdown.y + 1} ${touchdown.z}
input 1 0 0 1 420
wait until ship.dock_distance < 4.3 timeout 510
input 0 0 0 0 1
wait frames 20
assert !camera.inside_solid && !water.feet_submerged
look at ${touchdown.x} ${touchdown.y + 1} ${touchdown.z}
wait frames 8
assert !camera.inside_solid
ship enter
wait frames 12
assert ship.driving && !ship.docked
look -1.17 1.35
ship cruise 0
ship input 0 0 1 600
wait until player.position.y > -67 timeout 400
assert !camera.inside_solid && ship.waits == 0
# h10
screenshot
wait until player.position.y + ship.braking_distance > 373 timeout 640
ship brake
wait until !ship.braking && ship.speed == 0 timeout 400
look 1.45 -.5
wait frames 18
assert !camera.inside_solid && ship.waits == 0 && player.position.y > 350
assert render.coverage.far_missing == 0 && render.coverage.live_missing == 0
assert !camera.inside_solid
exit 0
