# Isolated touchdown on a natural shelf. Radial 3514 is a rock surface
# about 2.56 km above the land at the same address. Reload the parked ship.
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
surface address 0 253291 224888 2580 1.48 0
wait frames 16
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 10500
wait frames 12
assert render.coverage.live_requested > 0 && render.coverage.live_local > 0
screenshot
cell inspect address 0 253291 224888 3513
assert cell.known && cell.block == "Stone"
cell inspect address 0 253291 224888 3514
assert cell.known && cell.block == "Air"
ship begin
view third
wait frames 16
screenshot
ship input 0 0 -1 90
wait frames 105
screenshot
ship brake
wait until ship.speed == 0 timeout 420
assert player.position.y > 3513.99 && player.position.y < 3514.02
assert ship.contacts == 1 && ship.waits == 0 && !camera.inside_solid
view first
ship exit
wait frames 16
screenshot
assert !ship.driving && ship.docked && !camera.inside_solid
let z0 = player.position.z
input -1 0 0 0 24
wait until player.input_frames == 0 timeout 200
wait frames 8
assert player.position.z < z0 - 1.5 && !camera.inside_solid
let walked = player.position.z
cell inspect -125239 3514 -80488
assert cell.known && cell.block == "Air"
block set -125239 3514 -80488 Glass
cell inspect -125239 3514 -80488
assert cell.known && cell.block == "Glass"
wait frames 20
screenshot
save
load
wait frames 18
wait until stream.surface_ready && stream.cube.available timeout 7200
wait until render.coverage.far_patches > 0 && render.coverage.far_pending == 0 && render.coverage.live_pending == 0 && render.coverage.target_missing_sections == 0 timeout 10500
assert render.coverage.live_requested > 0 && render.coverage.live_local > 0
assert player.position.z > walked - 0.05 && player.position.z < walked + 0.05
assert !ship.driving && ship.docked && !camera.inside_solid
cell inspect -125239 3514 -80488
assert cell.known && cell.block == "Glass"
screenshot
mouse right
wait frames 20
screenshot
assert ship.driving && !ship.docked
ship input 0 0 1 102
wait frames 106
ship brake
wait until ship.speed == 0 timeout 420
assert player.position.y > 3550 && !camera.inside_solid && ship.waits == 0
screenshot
exit 0
