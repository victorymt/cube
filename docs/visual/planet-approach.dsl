# The stone shelf top is radial 3514, far above the surrounding terrain.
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
surface address 0 253291 224888 2580 1.48 0
wait frames 16
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 timeout 10500
cell inspect address 0 253291 224888 3513
assert cell.known && cell.block == "Stone"
cell inspect address 0 253291 224888 3514
assert cell.known && cell.block == "Air"
assert !ship.approach.active && ship.approach.clearance == -1
ship begin
view third
wait frames 16
assert ship.approach.active && ship.approach.below == "solid"
assert ship.approach.clearance > 2 && ship.approach.clearance < 64
assert player.position.y - ship.approach.clearance > 3513.99 && player.position.y - ship.approach.clearance < 3514.01
assert ship.approach.landing == "off" && ship.approach.path == "off"
assert ship.approach.seconds == -1 && ship.approach.drift == 0
screenshot
ship input 0 0 -1 90
wait until ship.approach.brake timeout 120
assert ship.approach.path == "solid" && ship.approach.descent > 0
assert ship.approach.distance > 0 && ship.approach.seconds > 0
assert ship.approach.distance <= ship.braking_distance + 0.5 * ship.speed
assert ship.contacts == 0 && !ship.braking
screenshot
# Respond to the warning, verify the stop and then deliberately touch down.
ship brake
wait until !ship.braking && ship.speed == 0 timeout 200
assert ship.contacts == 0 && ship.approach.clearance > 1.5
assert ship.approach.landing == "off" && !ship.approach.brake
ship input 0 0 -1 70
wait until ship.input_frames == 0 && ship.speed == 0 timeout 320
assert ship.approach.landing == "ready" && !ship.approach.brake
assert ship.approach.clearance < 0.01 && ship.approach.clearance >= 0
assert player.position.y > 3513.99 && player.position.y < 3514.02
assert ship.contacts == 1 && ship.waits == 0 && !camera.inside_solid
screenshot
ship exit
wait frames 8
assert !ship.driving && ship.docked && !ship.approach.active
assert ship.approach.landing == "off" && ship.approach.clearance == -1
exit 0
